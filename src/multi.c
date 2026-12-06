#include "pycurl.h"
#include "docstrings.h"

#define PYCURL_BEGIN_MULTI_CALLBACK(callback_name, retval) \
    PYCURL_BEGIN_CALLBACK_COMMON(PYCURL_GET_THREAD_STATE_MULTI, retval, callback_name)

/*************************************************************************
// static utility functions
**************************************************************************/


/* assert some CurlMultiObject invariants */
static void
assert_multi_state(const CurlMultiObject *self)
{
    assert(self != NULL);
    assert(PyObject_IsInstance((PyObject *) self, (PyObject *) p_CurlMulti_Type) == 1);
    if (self->state != NULL) {
        assert(self->multi_handle != NULL);
    }
}


static int
check_multi_state(const CurlMultiObject *self, int flags, const char *name)
{
    assert_multi_state(self);
    if ((flags & PYCURL_REQUIRE_HANDLE) && self->multi_handle == NULL) {
        PyErr_Format(ErrorObject, "cannot invoke %s() - no multi handle", name);
        return -1;
    }
    if ((flags & PYCURL_REQUIRE_NOT_RUNNING) && self->state != NULL) {
        PyErr_Format(ErrorObject, "cannot invoke %s() - multi_perform() is currently running", name);
        return -1;
    }
    return 0;
}


static int
easy_set_multi_ref(CurlObject *easy, CurlMultiObject *multi)
{
    PyObject *wr;

    assert(easy != NULL);
    assert(multi != NULL);

    wr = PyWeakref_NewRef((PyObject *) multi, NULL);
    if (wr == NULL) {
        return -1;
    }

    Py_CLEAR(easy->multi_weakref);
    easy->multi_weakref = wr;

    easy->multi_stack = multi;
    return 0;
}


static void
easy_clear_multi_ref(CurlObject *easy, CurlMultiObject *multi)
{
    assert(easy != NULL);

    if (easy->multi_stack == multi) {
        easy->multi_stack = NULL;
    }

    Py_CLEAR(easy->multi_weakref);
}


/*************************************************************************
// CurlMultiObject
**************************************************************************/

/* --------------- construct/destruct (i.e. open/close) --------------- */

/* constructor */
PYCURL_INTERNAL CurlMultiObject *
do_multi_new(PyTypeObject *subtype, PyObject *args, PyObject *kwds)
{
    CurlMultiObject *self;
    int *ptr;

    static char *kwlist[] = {"close_handles", NULL};
    int close_handles = 0;

    if (subtype == p_CurlMulti_Type && !PyArg_ParseTupleAndKeywords(args, kwds, "|$p", kwlist, &close_handles)) {
        return NULL;
    }

    /* Allocate python curl-multi object */
    self = (CurlMultiObject *) subtype->tp_alloc(subtype, 0);
    if (!self) {
        return NULL;
    }

    /* tp_alloc is expected to return zeroed memory */
    for (ptr = (int *) &self->dict;
        ptr < (int *) (((char *) self) + sizeof(CurlMultiObject));
        ++ptr)
            assert(*ptr == 0);

    self->easy_object_refs = PySet_New(NULL);
    if (self->easy_object_refs == NULL) {
        Py_DECREF(self);
        return NULL;
    }

    self->socket_object_dict = PyDict_New();
    if (self->socket_object_dict == NULL) {
        Py_DECREF(self);
        return NULL;
    }

#ifdef HAVE_CURLOPT_CLOSESOCKETFUNCTION
    self->closesocket_owners = pycurl_closesocket_owners_new();
    if (self->closesocket_owners == NULL) {
        Py_DECREF(self);
        return NULL;
    }
#endif

    /* Allocate libcurl multi handle */
    self->multi_handle = curl_multi_init();
    if (self->multi_handle == NULL) {
        Py_DECREF(self);
        PyErr_SetString(ErrorObject, "initializing curl-multi failed");
        return NULL;
    }

    self->close_handles = close_handles ? 1 : 0;
    return self;
}

#ifdef HAVE_CURLOPT_CLOSESOCKETFUNCTION
/* Phase for libcurl calls that close this multi's connections, or NONE when
   no closesocket callback can be reached. */
static int
util_multi_closesocket_phase(CurlMultiObject *self)
{
    if (!pycurl_closesocket_owners_any(self->closesocket_owners)) {
        return PYCURL_TEARDOWN_NONE;
    }
    return self->teardown == PYCURL_TEARDOWN_DEALLOC
        ? PYCURL_TEARDOWN_DEALLOC : PYCURL_TEARDOWN_FINALIZING;
}
#endif


static void
util_multi_close(CurlMultiObject *self)
{
    assert(self != NULL);

    self->state = NULL;

    if (self->multi_handle != NULL) {
        CURLM *multi_handle = self->multi_handle;
#ifdef HAVE_CURLOPT_CLOSESOCKETFUNCTION
        int phase = util_multi_closesocket_phase(self);
        int previous = phase ? pycurl_closesocket_teardown_enter(phase) : 0;
#endif
        /* Allow threads because callbacks can be invoked */
        PYCURL_BEGIN_ALLOW_THREADS
        curl_multi_cleanup(multi_handle);
        PYCURL_END_ALLOW_THREADS
#ifdef HAVE_CURLOPT_CLOSESOCKETFUNCTION
        if (phase) {
            pycurl_closesocket_teardown_leave(previous);
        }
#endif
        self->multi_handle = NULL;
    }
}


static void
util_multi_xdecref(CurlMultiObject *self)
{
    Py_CLEAR(self->dict);
    Py_CLEAR(self->t_cb);
    Py_CLEAR(self->s_cb);
#ifdef HAVE_CURL_MULTI_NOTIFY
    Py_CLEAR(self->n_cb);
#endif
    Py_CLEAR(self->socket_object_dict);
}


static int
util_multi_detach_easies(CurlMultiObject *self, int close_handles, int swallow_exceptions)
{
    if (!self->easy_object_refs) {
        return 0;
    }

    /* Iterate over a snapshot since closing easies can mutate the set. */
    PyObject *snapshot = PySequence_List(self->easy_object_refs);
    if (snapshot == NULL) {
        return -1;
    }

    Py_ssize_t i;
    Py_ssize_t snapshot_len = PyList_Size(snapshot);
    for (i = 0; i < snapshot_len; ++i) {
        PyObject *item = PyList_GetItem(snapshot, i);
        if (item == NULL) {
            Py_DECREF(snapshot);
            return -1;
        }
        CurlObject *easy = (CurlObject *) item;

        if (easy->multi_stack == NULL || easy->multi_stack != self) {
            continue;
        }

        if (self->multi_handle && easy->handle) {
            /* Removing a handle reports its final progress through a callback
             * of the easy, which this teardown cannot propagate either. */
            int easy_teardown = easy->teardown;
#ifdef HAVE_CURLOPT_CLOSESOCKETFUNCTION
            /* Removing a running transfer closes its connection too. */
            int phase = util_multi_closesocket_phase(self);
            int previous = phase ? pycurl_closesocket_teardown_enter(phase) : 0;
#endif

            easy->teardown = PYCURL_TEARDOWN_FINALIZING;
            PYCURL_BEGIN_ALLOW_THREADS
            (void)curl_multi_remove_handle(self->multi_handle, easy->handle);
            PYCURL_END_ALLOW_THREADS
            easy->teardown = easy_teardown;
#ifdef HAVE_CURLOPT_CLOSESOCKETFUNCTION
            if (phase) {
                pycurl_closesocket_teardown_leave(previous);
            }
#endif
        }

        easy_clear_multi_ref(easy, self);

        if (close_handles) {
            PyObject *result = PyObject_CallMethod((PyObject *)easy, "close", NULL);
            if (result) {
                Py_DECREF(result);
            } else if (swallow_exceptions) {
                PyErr_Clear();
            } else {
                Py_DECREF(snapshot);
                return -1;
            }
        }
    }

    Py_DECREF(snapshot);
    Py_CLEAR(self->easy_object_refs);

    return 0;
}


static int
util_multi_detach_and_close(CurlMultiObject *self, int close_handles,
                            int swallow_exceptions)
{
    if (util_multi_detach_easies(self, close_handles, swallow_exceptions) < 0) {
        return -1;
    }
    util_multi_close(self);
#ifdef HAVE_CURLOPT_CLOSESOCKETFUNCTION
    Py_CLEAR(self->closesocket_owners);
#endif
    if (self->socket_object_dict != NULL) {
        PyDict_Clear(self->socket_object_dict);
    }
    return PyErr_Occurred() ? -1 : 0;
}


PYCURL_INTERNAL void
do_multi_finalize(PyObject *op)
{
    CurlMultiObject *self = (CurlMultiObject *)op;
    PYCURL_BEGIN_SAVE_EXC

    if (check_multi_state(self, PYCURL_REQUIRE_NOT_RUNNING, "__del__") != 0) {
        PyErr_WriteUnraisable(op);
    } else {
        self->teardown = PYCURL_TEARDOWN_FINALIZING;
        if (util_multi_detach_and_close(self, 0, 1) < 0) {
            PyErr_WriteUnraisable(op);
        }
        self->teardown = PYCURL_TEARDOWN_NONE;
    }
    PYCURL_END_SAVE_EXC
}


PYCURL_INTERNAL void
do_multi_dealloc(CurlMultiObject *self)
{
    PyObject *op = (PyObject *)self;
    /* tp_dealloc can run while an exception is propagating (e.g. when
     * __init__ of a subclass rejects our arguments and the freshly
     * constructed object is immediately discarded). The cleanup below
     * calls back into Python, which must not observe that exception, so
     * stash it for the duration. */
    PYCURL_BEGIN_SAVE_EXC

    PyObject_GC_UnTrack(self);
    Py_TRASHCAN_BEGIN(self, do_multi_dealloc);

    PyObject_GC_Track(self);
    if (PyObject_CallFinalizerFromDealloc(op) < 0) {
        goto resurrected;
    }
    PyObject_GC_UnTrack(self);

    if (self->weakreflist != NULL) {
        PyObject_ClearWeakRefs(op);
    }

    /* A subclass __del__ that does not call super() replaces our finalizer, so
     * the multi handle can still be open here, with no Python allowed. The
     * callbacks are released below either way. Clearing them first keeps the
     * removals from reaching Python at all. */
    if (self->multi_handle != NULL) {
        self->teardown = PYCURL_TEARDOWN_DEALLOC;
        Py_CLEAR(self->s_cb);
        Py_CLEAR(self->t_cb);
#ifdef HAVE_CURL_MULTI_NOTIFY
        Py_CLEAR(self->n_cb);
#endif
        (void)util_multi_detach_and_close(self, 0, 1);
    }

    Py_CLEAR(self->easy_object_refs);
#ifdef HAVE_CURLOPT_CLOSESOCKETFUNCTION
    Py_CLEAR(self->closesocket_owners);
#endif
    util_multi_xdecref(self);

    CurlMulti_Type.tp_free(self);
resurrected:
    Py_TRASHCAN_END;

    if (PyErr_Occurred()) {
        PyErr_WriteUnraisable((PyObject *) &CurlMulti_Type);
    }
    PYCURL_END_SAVE_EXC
}


static PyObject *
do_multi_close(CurlMultiObject *self, PyObject *Py_UNUSED(ignored))
{
    int res;

    if (check_multi_state(self, PYCURL_REQUIRE_NOT_RUNNING, "close") != 0) {
        return NULL;
    }

    self->teardown = PYCURL_TEARDOWN_FINALIZING;
    res = util_multi_detach_and_close(self, self->close_handles, 0);
    self->teardown = PYCURL_TEARDOWN_NONE;
    if (res < 0) {
        return NULL;
    }
    Py_RETURN_NONE;
}


static PyObject *do_multi_get_closed(CurlMultiObject *self, void *Py_UNUSED(closure))
{
    if (self->multi_handle == NULL) {
        Py_RETURN_TRUE;
    } else {
        Py_RETURN_FALSE;
    }
}


/* --------------- GC support --------------- */

/* Drop references that may have created reference cycles. */
PYCURL_INTERNAL int
do_multi_clear(CurlMultiObject *self)
{
    util_multi_xdecref(self);
    return 0;
}

PYCURL_INTERNAL int
do_multi_traverse(CurlMultiObject *self, visitproc visit, void *arg)
{
    int err;
#undef VISIT
#define VISIT(v)    if ((v) != NULL && ((err = visit(v, arg)) != 0)) return err

    VISIT(self->dict);
    VISIT(self->easy_object_refs);
#ifdef HAVE_CURLOPT_CLOSESOCKETFUNCTION
    VISIT(self->closesocket_owners);
#endif
    VISIT(self->socket_object_dict);
    VISIT(self->t_cb);
    VISIT(self->s_cb);
#ifdef HAVE_CURL_MULTI_NOTIFY
    VISIT(self->n_cb);
#endif

    return 0;
#undef VISIT
}


/* --------------- setopt --------------- */

static int
multi_socket_callback(CURL *easy,
                      curl_socket_t s,
                      int what,
                      void *userp,
                      void *socketp)
{
    CurlMultiObject *self;
    PyObject *arglist;
    PyObject *py_socket = NULL;
    PyObject *result = NULL;
    int ret = -1;       /* assume error */
    PYCURL_DECLARE_THREAD_STATE;

    /* acquire thread */
    self = (CurlMultiObject *)userp;
    PYCURL_BEGIN_MULTI_CALLBACK(multi_socket_callback, ret);

    /* check args */
    if (self->s_cb == NULL) {
        ret = 0;
        goto silent_error;
    }

    if (socketp == NULL) {
        socketp = Py_None;
    }

    /* run callback */
    py_socket = PyLong_FromCurlSocket(s);
    if (py_socket == NULL) {
        goto verbose_error;
    }
    arglist = Py_BuildValue("(iOOO)", what, py_socket, userp, (PyObject *)socketp);
    Py_DECREF(py_socket);
    if (arglist == NULL) {
        goto verbose_error;
    }
    result = PyObject_Call(self->s_cb, arglist, NULL);
    Py_DECREF(arglist);
    if (result == NULL) {
        goto verbose_error;
    }

    /* None => success; otherwise reuse the easy-callback decode helper.
     * -1 aborts all in-progress transfers per CURLMOPT_SOCKETFUNCTION. */
    if (result == Py_None) {
        ret = 0;
    } else if (callback_return_value_to_int(result, "multi socket", &ret) != 0) {
        goto verbose_error;
    }

silent_error:
    Py_XDECREF(result);
    pycurl_report_teardown_error(self->teardown, self->s_cb);
    PYCURL_END_CALLBACK(ret);
verbose_error:
    print_callback_error_unless_teardown(self->teardown);
    goto silent_error;
}


static int
multi_timer_callback(CURLM *multi,
                     long timeout_ms,
                     void *userp)
{
    CurlMultiObject *self;
    PyObject *arglist;
    PyObject *result = NULL;
    int ret = -1;       /* assume error */
    PYCURL_DECLARE_THREAD_STATE;

    UNUSED(multi);

    /* acquire thread */
    self = (CurlMultiObject *)userp;
    PYCURL_BEGIN_MULTI_CALLBACK(multi_timer_callback, ret);

    /* check args */
    if (self->t_cb == NULL) {
        ret = 0;
        goto silent_error;
    }

    /* run callback */
    arglist = Py_BuildValue("(l)", timeout_ms);
    if (arglist == NULL) {
        goto verbose_error;
    }
    result = PyObject_Call(self->t_cb, arglist, NULL);
    Py_DECREF(arglist);
    if (result == NULL) {
        goto verbose_error;
    }

    /* None => success; otherwise reuse the easy-callback decode helper.
     * -1 aborts all in-progress transfers per CURLMOPT_TIMERFUNCTION. */
    if (result == Py_None) {
        ret = 0;
    } else if (callback_return_value_to_int(result, "multi timer", &ret) != 0) {
        goto verbose_error;
    }

silent_error:
    Py_XDECREF(result);
    pycurl_report_teardown_error(self->teardown, self->t_cb);
    PYCURL_END_CALLBACK(ret);
verbose_error:
    print_callback_error_unless_teardown(self->teardown);
    goto silent_error;
}


#ifdef HAVE_CURL_MULTI_NOTIFY
/* Map libcurl `easy` to its Python Curl, or NULL when unsafe. Borrowed ref. */
static CurlObject *
resolve_easy_to_curl(CurlMultiObject *self, CURL *easy)
{
    CurlObject *co = NULL;
    CURLcode res;

    if (easy == NULL) {
        return NULL;
    }
    res = curl_easy_getinfo(easy, CURLINFO_PRIVATE, (char **) &co);
    if (res != CURLE_OK || co == NULL) {
        return NULL;
    }
    if (!PyObject_TypeCheck((PyObject *) co, p_Curl_Type)) {
        return NULL;
    }
    if (co->handle != easy || co->multi_stack != self) {
        return NULL;
    }
    return co;
}


static void
multi_notify_callback(CURLM *multi,
                      unsigned int notification,
                      CURL *easy,
                      void *user_data)
{
    CurlMultiObject *self;
    CurlObject *co = NULL;
    PyObject *curl_arg = NULL;
    PyObject *arglist = NULL;
    PyObject *result = NULL;
    PYCURL_DECLARE_THREAD_STATE;

    UNUSED(multi);

    self = (CurlMultiObject *)user_data;
    if (Py_IsFinalizing()) {
        return;
    }
    PYCURL_GET_THREAD_STATE_MULTI;
    if (!PYCURL_PYTHON_ENTER()) {
        warn_failed_to_acquire_thread(
            "multi_notify_callback failed to acquire thread");
        return;
    }
    /* a pending exception would turn this callback's PyObject_Call into a
       SystemError, replacing the original */
    if (PyErr_Occurred()) {
        goto done;
    }

    /* The callback may fire during curl_multi_cleanup after Py_CLEAR(n_cb). */
    if (self->n_cb == NULL) {
        goto done;
    }

    co = resolve_easy_to_curl(self, easy);
    curl_arg = co ? (PyObject *) co : Py_None;

    arglist = Py_BuildValue("(IO)", notification, curl_arg);
    if (arglist == NULL) {
        goto verbose_error;
    }
    result = PyObject_Call(self->n_cb, arglist, NULL);
    Py_DECREF(arglist);
    if (result == NULL) {
        goto verbose_error;
    }
    /* Return value ignored; CURLMOPT_NOTIFYFUNCTION is void. */

done:
    Py_XDECREF(result);
    pycurl_report_teardown_error(self->teardown, self->n_cb);
    PYCURL_PYTHON_LEAVE();
    return;

verbose_error:
    print_callback_error_unless_teardown(self->teardown);
    goto done;
}
#endif /* HAVE_CURL_MULTI_NOTIFY */


#undef PYCURL_BEGIN_MULTI_CALLBACK


static PyObject *
do_multi_setopt_int(CurlMultiObject *self, int option, PyObject *obj)
{
    long d = PyLong_AsLong(obj);
    if (d == -1 && PyErr_Occurred()) {
        return NULL;
    }
    switch(option) {
    case CURLMOPT_MAXCONNECTS:
    case CURLMOPT_PIPELINING:
#ifdef HAVE_CURL_7_30_0_PIPELINE_OPTS
    case CURLMOPT_MAX_HOST_CONNECTIONS:
    case CURLMOPT_MAX_TOTAL_CONNECTIONS:
    case CURLMOPT_MAX_PIPELINE_LENGTH:
    case CURLMOPT_CONTENT_LENGTH_PENALTY_SIZE:
    case CURLMOPT_CHUNK_LENGTH_PENALTY_SIZE:
#endif
#ifdef HAVE_CURL_7_67_0_MULTI_STREAMS
    case CURLMOPT_MAX_CONCURRENT_STREAMS:
#endif
        curl_multi_setopt(self->multi_handle, option, d);
        break;
    default:
        PyErr_SetString(PyExc_TypeError, "integers are not supported for this option");
        return NULL;
    }
    Py_RETURN_NONE;
}


static PyObject *
do_multi_setopt_charpp(CurlMultiObject *self, int option, int which, PyObject *obj)
{
    Py_ssize_t len, i;
    int res;
    static const char *empty_list[] = { NULL };
    char **list = NULL;
    PyObject **encoded_objs = NULL;
    PyObject *encoded_obj = NULL;
    char *encoded_str;
    PyObject *rv = NULL;

    len = PyListOrTuple_Size(obj, which);
    if (len == 0) {
        res = curl_multi_setopt(self->multi_handle, option, empty_list);
        if (res != CURLE_OK) {
            CURLERROR_RETVAL_MULTI_DONE();
        }
        Py_RETURN_NONE;
    }

    /* add NULL terminator as the last list item */
    list = PyMem_New(char *, len+1);
    if (list == NULL) {
        PyErr_NoMemory();
        return NULL;
    }
    /* no need for the NULL terminator here */
    encoded_objs = PyMem_New(PyObject *, len);
    if (encoded_objs == NULL) {
        PyErr_NoMemory();
        goto done;
    }
    memset(encoded_objs, 0, sizeof(PyObject *) * len);

    for (i = 0; i < len; i++) {
        PyObject *listitem = PyListOrTuple_GetItem(obj, i, which);
        if (!PyText_Check(listitem)) {
            PyErr_SetString(ErrorObject, "list/tuple items must be strings");
            goto done;
        }
        encoded_str = PyText_AsString_NoNUL(listitem, &encoded_obj);
        if (encoded_str == NULL) {
            goto done;
        }
        list[i] = encoded_str;
        encoded_objs[i] = encoded_obj;
    }
    list[len] = NULL;

    res = curl_multi_setopt(self->multi_handle, option, list);
    if (res != CURLE_OK) {
        rv = NULL;
        CURLERROR_RETVAL_MULTI_DONE();
    }

    Py_INCREF(Py_None);
    rv = Py_None;
done:
    if (encoded_objs) {
        for (i = 0; i < len; i++) {
            Py_XDECREF(encoded_objs[i]);
        }
        PyMem_Free(encoded_objs);
    }
    PyMem_Free(list);
    return rv;
}


static PyObject *
do_multi_setopt_list(CurlMultiObject *self, int option, int which, PyObject *obj)
{
    switch(option) {
#ifdef HAVE_CURL_7_30_0_PIPELINE_OPTS
    case CURLMOPT_PIPELINING_SITE_BL:
    case CURLMOPT_PIPELINING_SERVER_BL:
#endif
        return do_multi_setopt_charpp(self, option, which, obj);
        break;
    default:
        PyErr_SetString(PyExc_TypeError, "lists/tuples are not supported for this option");
        return NULL;
    }
    Py_RETURN_NONE;
}


static PyObject *
do_multi_setopt_callable(CurlMultiObject *self, int option, PyObject *obj)
{
    /* We use function types here to make sure that our callback
     * definitions exactly match the <curl/multi.h> interface.
     */
    const curl_multi_timer_callback t_cb = multi_timer_callback;
    const curl_socket_callback s_cb = multi_socket_callback;
#ifdef HAVE_CURL_MULTI_NOTIFY
    const curl_notify_callback n_cb = multi_notify_callback;
#endif

    switch(option) {
    case CURLMOPT_SOCKETFUNCTION:
        curl_multi_setopt(self->multi_handle, CURLMOPT_SOCKETFUNCTION, s_cb);
        curl_multi_setopt(self->multi_handle, CURLMOPT_SOCKETDATA, self);
        Py_INCREF(obj);
        Py_CLEAR(self->s_cb);
        self->s_cb = obj;
        break;
    case CURLMOPT_TIMERFUNCTION:
        curl_multi_setopt(self->multi_handle, CURLMOPT_TIMERFUNCTION, t_cb);
        curl_multi_setopt(self->multi_handle, CURLMOPT_TIMERDATA, self);
        Py_INCREF(obj);
        Py_CLEAR(self->t_cb);
        self->t_cb = obj;
        break;
#ifdef HAVE_CURL_MULTI_NOTIFY
    case CURLMOPT_NOTIFYFUNCTION:
        curl_multi_setopt(self->multi_handle, CURLMOPT_NOTIFYFUNCTION, n_cb);
        curl_multi_setopt(self->multi_handle, CURLMOPT_NOTIFYDATA, self);
        Py_INCREF(obj);
        Py_CLEAR(self->n_cb);
        self->n_cb = obj;
        break;
#endif
    default:
        PyErr_SetString(PyExc_TypeError, "callables are not supported for this option");
        return NULL;
    }
    Py_RETURN_NONE;
}


static PyObject *
do_multi_setopt_none(CurlMultiObject *self, int option, PyObject *obj)
{
    switch(option) {
#ifdef HAVE_CURL_7_30_0_PIPELINE_OPTS
    case CURLMOPT_PIPELINING_SITE_BL:
    case CURLMOPT_PIPELINING_SERVER_BL:
        curl_multi_setopt(self->multi_handle, option, NULL);
        break;
#endif
    case CURLMOPT_SOCKETFUNCTION:
        curl_multi_setopt(self->multi_handle, CURLMOPT_SOCKETFUNCTION, NULL);
        curl_multi_setopt(self->multi_handle, CURLMOPT_SOCKETDATA, NULL);
        Py_CLEAR(self->s_cb);
        break;
    case CURLMOPT_TIMERFUNCTION:
        curl_multi_setopt(self->multi_handle, CURLMOPT_TIMERFUNCTION, NULL);
        curl_multi_setopt(self->multi_handle, CURLMOPT_TIMERDATA, NULL);
        Py_CLEAR(self->t_cb);
        break;
#ifdef HAVE_CURL_MULTI_NOTIFY
    case CURLMOPT_NOTIFYFUNCTION:
        curl_multi_setopt(self->multi_handle, CURLMOPT_NOTIFYFUNCTION, NULL);
        curl_multi_setopt(self->multi_handle, CURLMOPT_NOTIFYDATA, NULL);
        Py_CLEAR(self->n_cb);
        break;
#endif
    default:
        PyErr_SetString(PyExc_TypeError, "unsetting is not supported for this option");
        return NULL;
    }
    Py_RETURN_NONE;
}


static PyObject *
do_multi_setopt(CurlMultiObject *self, PyObject *args)
{
    int option, which;
    PyObject *obj;

    if (!PyArg_ParseTuple(args, "iO:setopt", &option, &obj))
        return NULL;
    if (check_multi_state(self, PYCURL_REQUIRE_HANDLE | PYCURL_REQUIRE_NOT_RUNNING, "setopt") != 0)
        return NULL;

    /* Early checks of option value */
    if (option <= 0)
        goto error;
    if (option >= (int)CURLOPTTYPE_OFF_T + MOPTIONS_SIZE)
        goto error;
    if (option % 10000 >= MOPTIONS_SIZE)
        goto error;

    /* Handle unsetting of options */
    if (obj == Py_None) {
        return do_multi_setopt_none(self, option, obj);
    }

    /* Handle the case of integer arguments */
    if (PyLong_Check(obj)) {
        return do_multi_setopt_int(self, option, obj);
    }

    /* Handle the case of list or tuple objects */
    which = PyListOrTuple_Check(obj);
    if (which) {
        return do_multi_setopt_list(self, option, which, obj);
    }

    if (PyFunction_Check(obj) || PyCFunction_Check(obj) ||
        PyCallable_Check(obj) || PyMethod_Check(obj)) {
        return do_multi_setopt_callable(self, option, obj);
    }

    /* Failed to match any of the function signatures -- return error */
error:
    PyErr_SetString(PyExc_TypeError, "invalid arguments to setopt");
    return NULL;
}


/* --------------- notify --------------- */

#ifdef HAVE_CURL_MULTI_NOTIFY
static PyObject *
util_multi_notify_set(CurlMultiObject *self, PyObject *args,
                      CURLMcode (*op)(CURLM *, unsigned int),
                      const char *name)
{
    Py_ssize_t i, n;

    if (check_multi_state(self, PYCURL_REQUIRE_HANDLE | PYCURL_REQUIRE_NOT_RUNNING, name) != 0) {
        return NULL;
    }

    n = PyTuple_GET_SIZE(args);
    if (n == 0) {
        PyErr_Format(PyExc_TypeError,
            "%s requires at least one notification", name);
        return NULL;
    }

    for (i = 0; i < n; ++i) {
        unsigned long v = PyLong_AsUnsignedLong(PyTuple_GET_ITEM(args, i));
        CURLMcode res;
        if (v == (unsigned long)-1 && PyErr_Occurred()) {
            return NULL;
        }
        if (v > UINT_MAX) {
            PyErr_Format(PyExc_OverflowError,
                "%s notification value out of range", name);
            return NULL;
        }
        res = op(self->multi_handle, (unsigned int)v);
        if (res != CURLM_OK) {
            char err_msg[64];
            snprintf(err_msg, sizeof(err_msg), "%s failed", name);
            CURLERROR_MSG(err_msg);
        }
    }
    Py_RETURN_NONE;
}


static PyObject *
do_multi_notify_enable(CurlMultiObject *self, PyObject *args)
{
    return util_multi_notify_set(self, args,
        curl_multi_notify_enable, "notify_enable");
}


static PyObject *
do_multi_notify_disable(CurlMultiObject *self, PyObject *args)
{
    return util_multi_notify_set(self, args,
        curl_multi_notify_disable, "notify_disable");
}
#endif /* HAVE_CURL_MULTI_NOTIFY */


/* --------------- timeout --------------- */

static PyObject *
do_multi_timeout(CurlMultiObject *self, PyObject *Py_UNUSED(ignored))
{
    CURLMcode res;
    long timeout;

    if (check_multi_state(self, PYCURL_REQUIRE_HANDLE | PYCURL_REQUIRE_NOT_RUNNING, "timeout") != 0) {
        return NULL;
    }

    res = curl_multi_timeout(self->multi_handle, &timeout);
    if (res != CURLM_OK) {
        CURLERROR_MSG("timeout failed");
    }

    /* Return number of millisecs until timeout */
    return Py_BuildValue("l", timeout);
}


/* --------------- assign / unassign --------------- */

static PyObject *
util_multi_assign(CurlMultiObject *self, PyObject *socket_obj,
                  PyObject *obj, const char *name)
{
    CURLMcode res;
    curl_socket_t socket;
    int clear;
    PyObject *old;

    if (PyLong_AsCurlSocket(socket_obj, &socket) != 0) {
        return NULL;
    }
    /* Flag 1 only: curl_multi_assign() is callback-safe, so we do not block
     * calls made while multi_perform()/socket_action() is on the stack. */
    if (check_multi_state(self, PYCURL_REQUIRE_HANDLE, name) != 0) {
        return NULL;
    }

    clear = (obj == Py_None);
    old = PyDict_GetItem(self->socket_object_dict, socket_obj);
    Py_XINCREF(old);

    /* First, update dict keeping previous value */
    if (clear) {
        if (old && PyDict_DelItem(self->socket_object_dict, socket_obj) < 0) {
            Py_DECREF(old);
            return NULL;
        }
    } else {
        if (PyDict_SetItem(self->socket_object_dict, socket_obj, obj) < 0) {
            Py_XDECREF(old);
            return NULL;
        }
    }

    res = curl_multi_assign(self->multi_handle, socket, clear ? NULL : (void *)obj);
    if (res != CURLM_OK) {
        /* Oversized: formatted message is at most "unassign failed". */
        char err_msg[64];
        /* Restore previous value */
        if (old) {
            if (PyDict_SetItem(self->socket_object_dict, socket_obj, old) < 0) {
                PyErr_Clear();
            }
            Py_DECREF(old);
        } else if (!clear) {
            if (PyDict_DelItem(self->socket_object_dict, socket_obj) < 0) {
                PyErr_Clear();
            }
        }
        snprintf(err_msg, sizeof(err_msg), "%s failed", name);
        CURLERROR_MSG(err_msg);
        return NULL;
    }

    Py_XDECREF(old);
    Py_RETURN_NONE;
}

static PyObject *
do_multi_assign(CurlMultiObject *self, PyObject *args)
{
    PyObject *socket_obj;
    PyObject *obj;

    if (!PyArg_ParseTuple(args, "OO:assign", &socket_obj, &obj)) {
        return NULL;
    }
    return util_multi_assign(self, socket_obj, obj, "assign");
}

static PyObject *
do_multi_unassign(CurlMultiObject *self, PyObject *args)
{
    PyObject *socket_obj;

    if (!PyArg_ParseTuple(args, "O:unassign", &socket_obj)) {
        return NULL;
    }
    return util_multi_assign(self, socket_obj, Py_None, "unassign");
}


/* --------------- socket_action --------------- */
static PyObject *
do_multi_socket_action(CurlMultiObject *self, PyObject *args)
{
    CURLMcode res;
    curl_socket_t socket;
    PyObject *socket_obj;
    int ev_bitmask;
    int running = -1;

    if (!PyArg_ParseTuple(args, "Oi:socket_action", &socket_obj, &ev_bitmask)) {
        return NULL;
    }
    if (PyLong_AsCurlSocket(socket_obj, &socket) != 0) {
        return NULL;
    }
    if (check_multi_state(self, PYCURL_REQUIRE_HANDLE | PYCURL_REQUIRE_NOT_RUNNING, "socket_action") != 0) {
        return NULL;
    }

    PYCURL_BEGIN_ALLOW_THREADS
    res = curl_multi_socket_action(self->multi_handle, socket, ev_bitmask, &running);
    PYCURL_END_ALLOW_THREADS

    if (check_pending_python_exception_or_signal() != 0) {
        return NULL;
    }

    if (res != CURLM_OK) {
        CURLERROR_MSG("multi_socket_action failed");
    }
    /* Return a tuple with the result and the number of running handles */
    return Py_BuildValue("(ii)", (int)res, running);
}

/* --------------- socket_all --------------- */

static PyObject *
do_multi_socket_all(CurlMultiObject *self, PyObject *Py_UNUSED(ignored))
{
    CURLMcode res;
    int running = -1;

    if (PyErr_WarnEx(PyExc_DeprecationWarning, "socket_all is deprecated; use socket_action", 1) != 0) {
        return NULL;
    }

    if (check_multi_state(self, PYCURL_REQUIRE_HANDLE | PYCURL_REQUIRE_NOT_RUNNING, "socket_all") != 0) {
        return NULL;
    }

    PYCURL_BEGIN_ALLOW_THREADS
    PYCURL_IGNORE_DEPRECATED_BEGIN
    res = curl_multi_socket_all(self->multi_handle, &running);
    PYCURL_IGNORE_DEPRECATED_END
    PYCURL_END_ALLOW_THREADS

    if (check_pending_python_exception_or_signal() != 0) {
        return NULL;
    }

    /* We assume these errors are ok, otherwise raise exception */
    if (res != CURLM_OK && res != CURLM_CALL_MULTI_PERFORM) {
        CURLERROR_MSG("perform failed");
    }

    /* Return a tuple with the result and the number of running handles */
    return Py_BuildValue("(ii)", (int)res, running);
}


/* --------------- perform --------------- */

static PyObject *
do_multi_perform(CurlMultiObject *self, PyObject *Py_UNUSED(ignored))
{
    CURLMcode res;
    int running = -1;

    if (check_multi_state(self, PYCURL_REQUIRE_HANDLE | PYCURL_REQUIRE_NOT_RUNNING, "perform") != 0) {
        return NULL;
    }

    PYCURL_BEGIN_ALLOW_THREADS
    res = curl_multi_perform(self->multi_handle, &running);
    PYCURL_END_ALLOW_THREADS

    if (check_pending_python_exception_or_signal() != 0) {
        return NULL;
    }

    /* We assume these errors are ok, otherwise raise exception */
    if (res != CURLM_OK && res != CURLM_CALL_MULTI_PERFORM) {
        CURLERROR_MSG("perform failed");
    }

    /* Return a tuple with the result and the number of running handles */
    return Py_BuildValue("(ii)", (int)res, running);
}


/* --------------- add_handle/remove_handle --------------- */

/* static utility function */
static int
check_multi_add_remove(const CurlMultiObject *self, const CurlObject *obj)
{
    /* check CurlMultiObject status */
    assert_multi_state(self);
    if (self->multi_handle == NULL) {
        PyErr_SetString(ErrorObject, "cannot add/remove handle - multi-stack is closed");
        return -1;
    }
    if (self->state != NULL) {
        PyErr_SetString(ErrorObject, "cannot add/remove handle - multi_perform() already running");
        return -1;
    }
    /* check CurlObject status */
    assert_curl_state(obj);
    if (obj->state != NULL) {
        PyErr_SetString(ErrorObject, "cannot add/remove handle - perform() of curl object already running");
        return -1;
    }
    if (obj->multi_stack != NULL && obj->multi_stack != self) {
        PyErr_SetString(ErrorObject, "cannot add/remove handle - curl object already on another multi-stack");
        return -1;
    }
    return 0;
}


static PyObject *
do_multi_add_handle(CurlMultiObject *self, PyObject *args)
{
    CurlObject *obj;
    CURLMcode res;

    if (!PyArg_ParseTuple(args, "O!:add_handle", p_Curl_Type, &obj)) {
        return NULL;
    }
    if (check_multi_add_remove(self, obj) != 0) {
        return NULL;
    }
    if (obj->handle == NULL) {
        PyErr_SetString(ErrorObject, "curl object already closed");
        return NULL;
    }
    if (obj->multi_stack == self) {
        PyErr_SetString(ErrorObject, "curl object already on this multi-stack");
        return NULL;
    }

    if (PySet_Add(self->easy_object_refs, (PyObject *) obj) < 0) {
        return NULL;
    }

    assert(obj->multi_stack == NULL);
    /* Before the libcurl call, which can run a callback that reaches the easy:
     * without the back reference, close() does not see the running multi. */
    if (easy_set_multi_ref(obj, self) < 0) {
        (void) PySet_Discard(self->easy_object_refs, (PyObject *) obj);
        return NULL;
    }

#ifdef HAVE_CURLOPT_CLOSESOCKETFUNCTION
    {
        CurlShareObject *share = easy_get_share(obj);
        PyObject *share_owners = NULL;
        int rc;

        if (share != NULL) {
            share_owners = share_get_closesocket_owners(share);
            Py_DECREF(share);
        }
        /* A share's connection can finish closing in this multi's shutdown list. */
        rc = pycurl_closesocket_owners_add(self->closesocket_owners,
                                           obj->closesocket_owner);
        if (rc == 0) {
            rc = pycurl_closesocket_owners_add(self->closesocket_owners,
                                               share_owners);
        }
        Py_XDECREF(share_owners);
        if (rc != 0) {
            easy_clear_multi_ref(obj, self);
            (void) PySet_Discard(self->easy_object_refs, (PyObject *) obj);
            return NULL;
        }
    }
#endif

    /* Allow threads because callbacks can be invoked */
    PYCURL_BEGIN_ALLOW_THREADS
    res = curl_multi_add_handle(self->multi_handle, obj->handle);
    PYCURL_END_ALLOW_THREADS
    if (res != CURLM_OK) {
        easy_clear_multi_ref(obj, self);
        PySet_Discard(self->easy_object_refs, (PyObject *) obj);
        CURLERROR_MSG("curl_multi_add_handle() failed due to internal errors");
    }

    Py_RETURN_NONE;
}


static PyObject *
do_multi_remove_handle(CurlMultiObject *self, PyObject *args)
{
    CurlObject *obj;
    CURLMcode res;

    if (!PyArg_ParseTuple(args, "O!:remove_handle", p_Curl_Type, &obj)) {
        return NULL;
    }
    if (check_multi_add_remove(self, obj) != 0) {
        return NULL;
    }
    if (obj->handle == NULL) {
        /* CurlObject handle already closed -- ignore */
        if (PySet_Discard(self->easy_object_refs, (PyObject *)obj) < 0) {
            PyErr_Clear();
        }
        goto done;
    }
    if (obj->multi_stack != self) {
        PyErr_SetString(ErrorObject, "curl object not on this multi-stack");
        return NULL;
    }
    /* Allow threads because callbacks can be invoked */
    PYCURL_BEGIN_ALLOW_THREADS
    res = curl_multi_remove_handle(self->multi_handle, obj->handle);
    PYCURL_END_ALLOW_THREADS
    if (res == CURLM_OK) {
        PySet_Discard(self->easy_object_refs, (PyObject *) obj);
    } else {
        CURLERROR_MSG("curl_multi_remove_handle() failed due to internal errors");
    }
    assert(obj->multi_stack == self);
    easy_clear_multi_ref(obj, self);
done:
    Py_RETURN_NONE;
}


/* --------------- fdset ---------------------- */

static PyObject *
do_multi_fdset(CurlMultiObject *self, PyObject *Py_UNUSED(ignored))
{
    CURLMcode res;
    int max_fd = -1, fd;
    PyObject *ret = NULL;
    PyObject *read_list = NULL, *write_list = NULL, *except_list = NULL;
    PyObject *py_fd = NULL;

    if (check_multi_state(self, PYCURL_REQUIRE_HANDLE | PYCURL_REQUIRE_NOT_RUNNING, "fdset") != 0) {
        return NULL;
    }

    /* Clear file descriptor sets */
    FD_ZERO(&self->read_fd_set);
    FD_ZERO(&self->write_fd_set);
    FD_ZERO(&self->exc_fd_set);

    /* Don't bother releasing the gil as this is just a data structure operation */
    res = curl_multi_fdset(self->multi_handle, &self->read_fd_set,
                           &self->write_fd_set, &self->exc_fd_set, &max_fd);
    if (res != CURLM_OK) {
        CURLERROR_MSG("curl_multi_fdset() failed due to internal errors");
    }

    /* Allocate lists. */
    if ((read_list = PyList_New((Py_ssize_t)0)) == NULL) goto error;
    if ((write_list = PyList_New((Py_ssize_t)0)) == NULL) goto error;
    if ((except_list = PyList_New((Py_ssize_t)0)) == NULL) goto error;

    /* Populate lists */
    for (fd = 0; fd < max_fd + 1; fd++) {
        if (FD_ISSET(fd, &self->read_fd_set)) {
            if ((py_fd = PyLong_FromLong((long)fd)) == NULL) goto error;
            if (PyList_Append(read_list, py_fd) != 0) goto error;
            Py_DECREF(py_fd);
            py_fd = NULL;
        }
        if (FD_ISSET(fd, &self->write_fd_set)) {
            if ((py_fd = PyLong_FromLong((long)fd)) == NULL) goto error;
            if (PyList_Append(write_list, py_fd) != 0) goto error;
            Py_DECREF(py_fd);
            py_fd = NULL;
        }
        if (FD_ISSET(fd, &self->exc_fd_set)) {
            if ((py_fd = PyLong_FromLong((long)fd)) == NULL) goto error;
            if (PyList_Append(except_list, py_fd) != 0) goto error;
            Py_DECREF(py_fd);
            py_fd = NULL;
        }
    }

    /* Return a tuple with the 3 lists */
    ret = Py_BuildValue("(OOO)", read_list, write_list, except_list);
error:
    Py_XDECREF(py_fd);
    Py_XDECREF(except_list);
    Py_XDECREF(write_list);
    Py_XDECREF(read_list);
    return ret;
}


/* --------------- info_read --------------- */

static PyObject *
do_multi_info_read(CurlMultiObject *self, PyObject *args)
{
    PyObject *ret = NULL;
    PyObject *ok_list = NULL, *err_list = NULL;
    CURLMsg *msg;
    int in_queue = 0, num_results = INT_MAX;

    /* Sanity checks */
    if (!PyArg_ParseTuple(args, "|i:info_read", &num_results)) {
        return NULL;
    }
    if (num_results <= 0) {
        PyErr_SetString(ErrorObject, "argument to info_read must be greater than zero");
        return NULL;
    }
    /* curl_multi_info_read() is callback-safe (just drains a queue), so
     * skip PYCURL_REQUIRE_NOT_RUNNING — M_NOTIFY_INFO_READ users drain
     * results from inside the notify callback. */
    if (check_multi_state(self, PYCURL_REQUIRE_HANDLE, "info_read") != 0) {
        return NULL;
    }

    if ((ok_list = PyList_New((Py_ssize_t)0)) == NULL) goto error;
    if ((err_list = PyList_New((Py_ssize_t)0)) == NULL) goto error;

    /* Loop through up to 'num_results' messages */
    while (num_results-- > 0) {
        CURLcode res;
        CurlObject *co = NULL;

        if ((msg = curl_multi_info_read(self->multi_handle, &in_queue)) == NULL) {
            break;
        }

        /* Fetch the curl object that corresponds to the curl handle in the message */
        res = curl_easy_getinfo(msg->easy_handle, CURLINFO_PRIVATE, (char **) &co);
        if (res != CURLE_OK || co == NULL) {
            Py_DECREF(err_list);
            Py_DECREF(ok_list);
            CURLERROR_MSG("Unable to fetch curl handle from curl object");
        }
        assert(PyObject_IsInstance((PyObject *) co, (PyObject *) p_Curl_Type) == 1);
        if (msg->msg != CURLMSG_DONE) {
            /* FIXME: what does this mean ??? */
        }
        if (msg->data.result == CURLE_OK) {
            /* Append curl object to list of objects which succeeded */
            if (PyList_Append(ok_list, (PyObject *)co) != 0) {
                goto error;
            }
        }
        else {
            /* Create a result tuple that will get added to err_list. */
            PyObject *error_str = NULL;
            PyObject *v;
            error_str = PyUnicode_DecodeLocale(co->error, "surrogateescape");
            if (error_str == NULL) {
                goto error;
            }
            v = Py_BuildValue("(OiO)", (PyObject *)co, (int)msg->data.result, error_str);
            /* Append curl object to list of objects which failed */
            if (v == NULL || PyList_Append(err_list, v) != 0) {
                Py_XDECREF(error_str);
                Py_XDECREF(v);
                goto error;
            }
            Py_DECREF(v);
            Py_DECREF(error_str);
        }
    }
    /* Return (number of queued messages, [ok_objects], [error_objects]) */
    ret = Py_BuildValue("(iOO)", in_queue, ok_list, err_list);
error:
    Py_XDECREF(err_list);
    Py_XDECREF(ok_list);
    return ret;
}


/* --------------- select --------------- */

static PyObject *
do_multi_select(CurlMultiObject *self, PyObject *args)
{
    int max_fd = -1, n;
    double timeout = -1.0;
    struct timeval tv, *tvp;
    CURLMcode res;

    if (!PyArg_ParseTuple(args, "d:select", &timeout)) {
        return NULL;
    }
    if (check_multi_state(self, PYCURL_REQUIRE_HANDLE | PYCURL_REQUIRE_NOT_RUNNING, "select") != 0) {
        return NULL;
    }

    if (timeout < 0 || timeout >= 365 * 24 * 60 * 60) {
        PyErr_SetString(PyExc_OverflowError, "invalid timeout period");
        return NULL;
    } else {
        long seconds = (long)timeout;
        timeout = timeout - (double)seconds;
        assert(timeout >= 0.0); assert(timeout < 1.0);
        tv.tv_sec = seconds;
        tv.tv_usec = (long)(timeout*1000000.0);
        tvp = &tv;
    }

    FD_ZERO(&self->read_fd_set);
    FD_ZERO(&self->write_fd_set);
    FD_ZERO(&self->exc_fd_set);

    res = curl_multi_fdset(self->multi_handle, &self->read_fd_set,
                           &self->write_fd_set, &self->exc_fd_set, &max_fd);
    if (res != CURLM_OK) {
        CURLERROR_MSG("multi_fdset failed");
    }

    if (max_fd < 0) {
        n = 0;
    }
    else {
        Py_BEGIN_ALLOW_THREADS
        n = select(max_fd + 1, &self->read_fd_set, &self->write_fd_set, &self->exc_fd_set, tvp);
        Py_END_ALLOW_THREADS
        /* info: like Python's socketmodule.c we do not raise an exception
         *       if select() fails - we'll leave it to the actual libcurl
         *       socket code to report any errors.
         */
    }

    return PyLong_FromLong(n);
}


static PyObject *do_curlmulti_getstate(CurlMultiObject *self, PyObject *Py_UNUSED(ignored))
{
    PyErr_SetString(PyExc_TypeError, "CurlMulti objects do not support serialization");
    return NULL;
}


static PyObject *do_curlmulti_setstate(CurlMultiObject *self, PyObject *args)
{
    PyErr_SetString(PyExc_TypeError, "CurlMulti objects do not support deserialization");
    return NULL;
}


static PyObject *do_curlmulti_enter(CurlMultiObject *self, PyObject *Py_UNUSED(ignored))
{
    Py_INCREF(self);
    return (PyObject *)self;
}


static PyObject *do_curlmulti_exit(CurlMultiObject *self, PyObject *args)
{
    PyObject *exc_type, *exc, *tb;

    if (!PyArg_ParseTuple(args, "OOO:__exit__", &exc_type, &exc, &tb))
        return NULL;

    PyObject *result = PyObject_CallMethod((PyObject *)self, "close", NULL);
    if (!result) {
        return NULL;
    }
    Py_DECREF(result);

    Py_RETURN_NONE;
}


static int
do_multi_sq_contains(PyObject *o, PyObject *obj)
{
    CurlMultiObject *self = (CurlMultiObject *)o;
    int rc;

    assert_multi_state(self);

    if (!PyObject_TypeCheck(obj, p_Curl_Type)) {
        PyErr_SetString(PyExc_TypeError,
                        "__contains__ expects a Curl object");
        return -1;
    }

    if (self->easy_object_refs == NULL) {
        return 0;
    }

    rc = PySet_Contains(self->easy_object_refs, obj);
    return rc;
}


/*************************************************************************
// type definitions
**************************************************************************/

/* --------------- methods --------------- */

PYCURL_INTERNAL PyMethodDef curlmultiobject_methods[] = {
    {"add_handle", (PyCFunction)do_multi_add_handle, METH_VARARGS, multi_add_handle_doc},
    {"close", (PyCFunction)do_multi_close, METH_NOARGS, multi_close_doc},
    {"fdset", (PyCFunction)do_multi_fdset, METH_NOARGS, multi_fdset_doc},
    {"info_read", (PyCFunction)do_multi_info_read, METH_VARARGS, multi_info_read_doc},
    {"perform", (PyCFunction)do_multi_perform, METH_NOARGS, multi_perform_doc},
    {"socket_action", (PyCFunction)do_multi_socket_action, METH_VARARGS, multi_socket_action_doc},
    {"socket_all", (PyCFunction)do_multi_socket_all, METH_NOARGS, multi_socket_all_doc},
    {"setopt", (PyCFunction)do_multi_setopt, METH_VARARGS, multi_setopt_doc},
    {"timeout", (PyCFunction)do_multi_timeout, METH_NOARGS, multi_timeout_doc},
    {"assign", (PyCFunction)do_multi_assign, METH_VARARGS, multi_assign_doc},
    {"unassign", (PyCFunction)do_multi_unassign, METH_VARARGS, multi_unassign_doc},
    {"remove_handle", (PyCFunction)do_multi_remove_handle, METH_VARARGS, multi_remove_handle_doc},
    {"select", (PyCFunction)do_multi_select, METH_VARARGS, multi_select_doc},
#ifdef HAVE_CURL_MULTI_NOTIFY
    {"notify_enable", (PyCFunction)do_multi_notify_enable, METH_VARARGS, multi_notify_enable_doc},
    {"notify_disable", (PyCFunction)do_multi_notify_disable, METH_VARARGS, multi_notify_disable_doc},
#endif
    {"__getstate__", (PyCFunction)do_curlmulti_getstate, METH_NOARGS, NULL},
    {"__setstate__", (PyCFunction)do_curlmulti_setstate, METH_VARARGS, NULL},
    {"__enter__", (PyCFunction)do_curlmulti_enter, METH_NOARGS, NULL},
    {"__exit__", (PyCFunction)do_curlmulti_exit, METH_VARARGS, NULL},
    {NULL, NULL, 0, NULL}
};


/* --------------- getsets --------------- */

PYCURL_INTERNAL PyGetSetDef curlmultiobject_getsets[] = {
    {"closed", (getter)do_multi_get_closed, NULL, multi_closed_doc, NULL},
    {NULL, NULL, NULL, NULL, NULL}
};


/* --------------- Sequence methods --------------- */


static PySequenceMethods curlmulti_as_sequence = {
    0,                                  /* sq_length */
    0,                                  /* sq_concat */
    0,                                  /* sq_repeat */
    0,                                  /* sq_item */
    0,                                  /* was_sq_slice */
    0,                                  /* sq_ass_item */
    0,                                  /* was_sq_ass_slice */
    (objobjproc)do_multi_sq_contains,   /* sq_contains */
    0,                                  /* sq_inplace_concat */
    0,                                  /* sq_inplace_repeat */
};


/* --------------- setattr/getattr --------------- */


PYCURL_INTERNAL PyObject *
do_multi_getattro(PyObject *o, PyObject *n)
{
    PyObject *v;
    assert_multi_state((CurlMultiObject *)o);
    v = PyObject_GenericGetAttr(o, n);
    if( !v && PyErr_ExceptionMatches(PyExc_AttributeError) )
    {
        PyErr_Clear();
        v = my_getattro(o, n, ((CurlMultiObject *)o)->dict,
                        curlmultiobject_constants, curlmultiobject_methods);
    }
    return v;
}

PYCURL_INTERNAL int
do_multi_setattro(PyObject *o, PyObject *n, PyObject *v)
{
    assert_multi_state((CurlMultiObject *)o);
    return my_setattro(&((CurlMultiObject *)o)->dict, n, v);
}

PYCURL_INTERNAL PyTypeObject CurlMulti_Type = {
    PyVarObject_HEAD_INIT(NULL, 0)
    "pycurl.CurlMulti",         /* tp_name */
    sizeof(CurlMultiObject),    /* tp_basicsize */
    0,                          /* tp_itemsize */
    (destructor)do_multi_dealloc, /* tp_dealloc */
    0,                          /* tp_print */
    0,                          /* tp_getattr */
    0,                          /* tp_setattr */
    0,                          /* tp_reserved */
    0,                          /* tp_repr */
    0,                          /* tp_as_number */
    &curlmulti_as_sequence,     /* tp_as_sequence */
    0,                          /* tp_as_mapping */
    0,                          /* tp_hash  */
    0,                          /* tp_call */
    0,                          /* tp_str */
    (getattrofunc)do_multi_getattro, /* tp_getattro */
    (setattrofunc)do_multi_setattro, /* tp_setattro */
    0,                          /* tp_as_buffer */
    PYCURL_TYPE_FLAGS,          /* tp_flags */
    multi_doc,                   /* tp_doc */
    (traverseproc)do_multi_traverse, /* tp_traverse */
    (inquiry)do_multi_clear,    /* tp_clear */
    0,                          /* tp_richcompare */
    offsetof(CurlMultiObject, weakreflist), /* tp_weaklistoffset */
    0,                          /* tp_iter */
    0,                          /* tp_iternext */
    curlmultiobject_methods,    /* tp_methods */
    0,                          /* tp_members */
    curlmultiobject_getsets,    /* tp_getset */
    0,                          /* tp_base */
    0,                          /* tp_dict */
    0,                          /* tp_descr_get */
    0,                          /* tp_descr_set */
    0,                          /* tp_dictoffset */
    0,                          /* tp_init */
    PyType_GenericAlloc,        /* tp_alloc */
    (newfunc)do_multi_new,      /* tp_new */
    PyObject_GC_Del,            /* tp_free */
    0,                          /* tp_is_gc */
    0,                          /* tp_bases */
    0,                          /* tp_mro */
    0,                          /* tp_cache */
    0,                          /* tp_subclasses */
    0,                          /* tp_weaklist */
    0,                          /* tp_del */
    0,                          /* tp_version_tag */
    do_multi_finalize,          /* tp_finalize */
};

/* vi:ts=4:et:nowrap
 */
