#include "pycurl.h"
#include "docstrings.h"


#ifndef HAVE_CURL_SETOPT_SLIST_COPY
/*************************************************************************
// CurlSlistObject
**************************************************************************/

PYCURL_INTERNAL int
util_curlslist_update(CurlSlistObject **old, struct curl_slist *slist)
{
    CurlSlistObject *new_obj = PyObject_New(CurlSlistObject, p_CurlSlist_Type);
    if (new_obj == NULL) {
        return -1;
    }
    new_obj->slist = slist;
    Py_XDECREF(*old);
    *old = new_obj;
    return 0;
}

PYCURL_INTERNAL void
do_curlslist_dealloc(CurlSlistObject *self) {
    if (self->slist != NULL) {
        curl_slist_free_all(self->slist);
        self->slist = NULL;
    }
    CurlSlist_Type.tp_free(self);
}

PYCURL_INTERNAL PyTypeObject CurlSlist_Type = {
    PyVarObject_HEAD_INIT(NULL, 0)
    "pycurl.CurlSlist",         /* tp_name */
    sizeof(CurlSlistObject),    /* tp_basicsize */
    0,                          /* tp_itemsize */
    (destructor)do_curlslist_dealloc, /* tp_dealloc */
    0,                          /* tp_print / tp_vectorcall_offset */
    0,                          /* tp_getattr */
    0,                          /* tp_setattr */
    0,                          /* tp_reserved / tp_as_async */
    0,                          /* tp_repr */
    0,                          /* tp_as_number */
    0,                          /* tp_as_sequence */
    0,                          /* tp_as_mapping */
    0,                          /* tp_hash */
    0,                          /* tp_call */
    0,                          /* tp_str */
    0,                          /* tp_getattro */
    0,                          /* tp_setattro */
    0,                          /* tp_as_buffer */
    0,                          /* tp_flags */
    0,                          /* tp_doc */
    0,                          /* tp_traverse */
    0,                          /* tp_clear */
    0,                          /* tp_richcompare */
    0,                          /* tp_weaklistoffset */
    0,                          /* tp_iter */
    0,                          /* tp_iternext */
    0,                          /* tp_methods */
    0,                          /* tp_members */
    0,                          /* tp_getset */
    0,                          /* tp_base */
    0,                          /* tp_dict */
    0,                          /* tp_descr_get */
    0,                          /* tp_descr_set */
    0,                          /* tp_dictoffset */
    0,                          /* tp_init */
    0,                          /* tp_alloc */
    0,                          /* tp_new */
    0,                          /* tp_free */
    0,                          /* tp_is_gc */
    0,                          /* tp_bases */
    0,                          /* tp_mro */
    0,                          /* tp_cache */
    0,                          /* tp_subclasses */
    0,                          /* tp_weaklist */
    0,                          /* tp_del */
    0,                          /* tp_version_tag */
    0,                          /* tp_finalize */
    0,                          /* tp_vectorcall */
};
#endif


/*************************************************************************
// CurlHttppostObject
**************************************************************************/

PYCURL_INTERNAL int
util_curlhttppost_update(CurlObject *obj, struct curl_httppost *httppost, PyObject *reflist)
{
    CurlHttppostObject *new_obj = PyObject_New(CurlHttppostObject, p_CurlHttppost_Type);
    if (new_obj == NULL) {
        return -1;
    }
    new_obj->httppost = httppost;
    new_obj->reflist = reflist;
    Py_XDECREF(obj->httppost);
    obj->httppost = new_obj;
    return 0;
}

PYCURL_INTERNAL void
do_curlhttppost_dealloc(CurlHttppostObject *self) {
    if (self->httppost != NULL) {
        PYCURL_IGNORE_DEPRECATED_BEGIN
        curl_formfree(self->httppost);
        PYCURL_IGNORE_DEPRECATED_END
        self->httppost = NULL;
    }
    Py_CLEAR(self->reflist);
    CurlHttppost_Type.tp_free(self);
}

PYCURL_INTERNAL PyTypeObject CurlHttppost_Type = {
    PyVarObject_HEAD_INIT(NULL, 0)
    "pycurl.CurlHttppost",      /* tp_name */
    sizeof(CurlHttppostObject), /* tp_basicsize */
    0,                          /* tp_itemsize */
    (destructor)do_curlhttppost_dealloc, /* tp_dealloc */
    0,                          /* tp_print / tp_vectorcall_offset */
    0,                          /* tp_getattr */
    0,                          /* tp_setattr */
    0,                          /* tp_reserved / tp_as_async */
    0,                          /* tp_repr */
    0,                          /* tp_as_number */
    0,                          /* tp_as_sequence */
    0,                          /* tp_as_mapping */
    0,                          /* tp_hash */
    0,                          /* tp_call */
    0,                          /* tp_str */
    0,                          /* tp_getattro */
    0,                          /* tp_setattro */
    0,                          /* tp_as_buffer */
    0,                          /* tp_flags */
    0,                          /* tp_doc */
    0,                          /* tp_traverse */
    0,                          /* tp_clear */
    0,                          /* tp_richcompare */
    0,                          /* tp_weaklistoffset */
    0,                          /* tp_iter */
    0,                          /* tp_iternext */
    0,                          /* tp_methods */
    0,                          /* tp_members */
    0,                          /* tp_getset */
    0,                          /* tp_base */
    0,                          /* tp_dict */
    0,                          /* tp_descr_get */
    0,                          /* tp_descr_set */
    0,                          /* tp_dictoffset */
    0,                          /* tp_init */
    0,                          /* tp_alloc */
    0,                          /* tp_new */
    0,                          /* tp_free */
    0,                          /* tp_is_gc */
    0,                          /* tp_bases */
    0,                          /* tp_mro */
    0,                          /* tp_cache */
    0,                          /* tp_subclasses */
    0,                          /* tp_weaklist */
    0,                          /* tp_del */
    0,                          /* tp_version_tag */
    0,                          /* tp_finalize */
    0,                          /* tp_vectorcall */
};


/*************************************************************************
// static utility functions
**************************************************************************/


/* assert some CurlObject invariants */
PYCURL_INTERNAL void
assert_curl_state(const CurlObject *self)
{
    assert(self != NULL);
    assert(PyObject_IsInstance((PyObject *) self, (PyObject *) p_Curl_Type) == 1);
    (void) pycurl_get_thread_state(self);
}


/* check state for methods */
PYCURL_INTERNAL int
check_curl_state(const CurlObject *self, int flags, const char *name)
{
    PyThreadState *callback_state;

    assert_curl_state(self);
    if ((flags & PYCURL_REQUIRE_HANDLE) && self->handle == NULL) {
        PyErr_Format(ErrorObject, "cannot invoke %s() - no curl handle", name);
        return -1;
    }
    callback_state = pycurl_get_thread_state(self);
    if ((flags & PYCURL_REQUIRE_NOT_RUNNING) && callback_state != NULL) {
        PyErr_Format(ErrorObject, "cannot invoke %s() - perform() is currently running", name);
        return -1;
    }
    if ((flags & PYCURL_REQUIRE_SAME_THREAD)
        && callback_state != NULL
        && PyThreadState_Get() != callback_state) {
        PyErr_Format(ErrorObject,
            "cannot invoke %s() - perform() is currently running "
            "on another thread", name);
        return -1;
    }
    return 0;
}


/*************************************************************************
// CurlObject
**************************************************************************/

/* --------------- construct/destruct (i.e. open/close) --------------- */

/* initializer - used to initialize curl easy handles for use with pycurl */
static int
util_curl_init(CurlObject *self)
{
    int res;

    /* Set curl error buffer and zero it */
    res = curl_easy_setopt(self->handle, CURLOPT_ERRORBUFFER, self->error);
    if (res != CURLE_OK) {
        return (-1);
    }
    memset(self->error, 0, sizeof(self->error));

    /* Set backreference */
    res = curl_easy_setopt(self->handle, CURLOPT_PRIVATE, (char *) self);
    if (res != CURLE_OK) {
        return (-1);
    }

    /* Enable NOPROGRESS by default, i.e. no progress output */
    res = curl_easy_setopt(self->handle, CURLOPT_NOPROGRESS, (long)1);
    if (res != CURLE_OK) {
        return (-1);
    }

    /* Disable VERBOSE by default, i.e. no verbose output */
    res = curl_easy_setopt(self->handle, CURLOPT_VERBOSE, (long)0);
    if (res != CURLE_OK) {
        return (-1);
    }

    /* Set default USERAGENT */
    assert(g_pycurl_useragent);
    res = curl_easy_setopt(self->handle, CURLOPT_USERAGENT, g_pycurl_useragent);
    if (res != CURLE_OK) {
        return (-1);
    }

    /* Set CAINFO/PROXY_CAINFO or CAPATH/PROXY_CAPATH if runtime autodetection enabled */
    #ifdef PYCURL_AUTODETECT_CA
    if (g_pycurl_autodetected_cainfo) {
        res = curl_easy_setopt(self->handle, CURLOPT_CAINFO, g_pycurl_autodetected_cainfo);
        if (res != CURLE_OK) {
            return (-1);
        }

        #if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 52, 0)
        res = curl_easy_setopt(self->handle, CURLOPT_PROXY_CAINFO, g_pycurl_autodetected_cainfo);
        if (res != CURLE_OK) {
            return (-1);
        }
        #endif
    } else if (g_pycurl_autodetected_capath) {
        res = curl_easy_setopt(self->handle, CURLOPT_CAPATH, g_pycurl_autodetected_capath);
        if (res != CURLE_OK) {
            return (-1);
        }

        #if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 52, 0)
        res = curl_easy_setopt(self->handle, CURLOPT_PROXY_CAPATH, g_pycurl_autodetected_capath);
        if (res != CURLE_OK) {
            return (-1);
        }
        #endif
    }
    #endif

    return (0);
}

/* constructor */
PYCURL_INTERNAL CurlObject *
do_curl_new(PyTypeObject *subtype, PyObject *args, PyObject *kwds)
{
    CurlObject *self;
    int res;
    int *ptr;

    if (subtype == p_Curl_Type && !PyArg_ParseTupleAndKeywords(args, kwds, "", empty_keywords)) {
        return NULL;
    }

    /* Allocate python curl object */
    self = (CurlObject *) subtype->tp_alloc(subtype, 0);
    if (self == NULL)
        return NULL;

    /* tp_alloc is expected to return zeroed memory */
    for (ptr = (int *) &self->dict;
        ptr < (int *) (((char *) self) + sizeof(CurlObject));
        ++ptr)
            assert(*ptr == 0);

    /* Initialize curl handle */
    self->handle = curl_easy_init();
    if (self->handle == NULL)
        goto error;

    res = util_curl_init(self);
    if (res < 0)
            goto error;
    /* Success - return new object */
    return self;

error:
    Py_DECREF(self);    /* this also closes self->handle */
    PyErr_SetString(ErrorObject, "initializing curl failed");
    return NULL;
}

/* duphandle */
PYCURL_INTERNAL CurlObject *
do_curl_duphandle(CurlObject *self, PyObject *Py_UNUSED(ignored))
{
    PyTypeObject *subtype;
    CurlObject *dup;
    int res;
    int *ptr;

    if (check_curl_state(self, PYCURL_REQUIRE_HANDLE, "duphandle") != 0) {
        return NULL;
    }

    /* Allocate python curl object */
    subtype = Py_TYPE(self);
    dup = (CurlObject *) subtype->tp_alloc(subtype, 0);
    if (dup == NULL)
        return NULL;

    /* tp_alloc is expected to return zeroed memory */
    for (ptr = (int *) &dup->dict;
        ptr < (int *) (((char *) dup) + sizeof(CurlObject));
        ++ptr)
            assert(*ptr == 0);

    /* Clone the curl handle */
    dup->handle = curl_easy_duphandle(self->handle);
    if (dup->handle == NULL)
        goto error;

    /* Set curl error buffer and zero it */
    res = curl_easy_setopt(dup->handle, CURLOPT_ERRORBUFFER, dup->error);
    if (res != CURLE_OK) {
        goto error;
    }
    memset(dup->error, 0, sizeof(dup->error));

    /* Set backreference */
    res = curl_easy_setopt(dup->handle, CURLOPT_PRIVATE, (char *) dup);
    if (res != CURLE_OK) {
        goto error;
    }

    /* Copy attribute dictionary */
    if (self->dict != NULL) {
        dup->dict = PyDict_Copy(self->dict);
        if (dup->dict == NULL) {
            goto error;
        }
    }

    /* Checking for CURLE_OK is not required here.
     * All values have already been successfully setopt'ed with self->handle. */

    /* Assign and incref python callback and update data pointers */
    if (self->w_cb != NULL) {
        dup->w_cb = Py_NewRef(self->w_cb);
        curl_easy_setopt(dup->handle, CURLOPT_WRITEDATA, dup);
    }
    dup->w_cb_memoryview = self->w_cb_memoryview;
    if (self->h_cb != NULL) {
        dup->h_cb = Py_NewRef(self->h_cb);
        curl_easy_setopt(dup->handle, CURLOPT_WRITEHEADER, dup);
    }
    dup->h_cb_memoryview = self->h_cb_memoryview;
    if (self->r_cb != NULL) {
        dup->r_cb = Py_NewRef(self->r_cb);
        curl_easy_setopt(dup->handle, CURLOPT_READDATA, dup);
    }
    if (self->pro_cb != NULL) {
        dup->pro_cb = Py_NewRef(self->pro_cb);
        curl_easy_setopt(dup->handle, CURLOPT_PROGRESSDATA, dup);
    }
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 32, 0)
    if (self->xferinfo_cb != NULL) {
        dup->xferinfo_cb = Py_NewRef(self->xferinfo_cb);
        curl_easy_setopt(dup->handle, CURLOPT_XFERINFODATA, dup);
    }
#endif
    if (self->debug_cb != NULL) {
        dup->debug_cb = Py_NewRef(self->debug_cb);
        curl_easy_setopt(dup->handle, CURLOPT_DEBUGDATA, dup);
    }
    if (self->ioctl_cb != NULL) {
        dup->ioctl_cb = Py_NewRef(self->ioctl_cb);
        PYCURL_IGNORE_DEPRECATED_BEGIN
        curl_easy_setopt(dup->handle, CURLOPT_IOCTLDATA, dup);
        PYCURL_IGNORE_DEPRECATED_END
    }
    if (self->opensocket_cb != NULL) {
        dup->opensocket_cb = Py_NewRef(self->opensocket_cb);
        curl_easy_setopt(dup->handle, CURLOPT_OPENSOCKETDATA, dup);
    }
#ifdef HAVE_CURLOPT_CLOSESOCKETFUNCTION
    if (self->closesocket_owner != NULL) {
        if (pycurl_curl_ensure_closesocket_owner(dup) != 0) {
            curl_easy_setopt(dup->handle, CURLOPT_CLOSESOCKETFUNCTION, NULL);
            curl_easy_setopt(dup->handle, CURLOPT_CLOSESOCKETDATA, NULL);
            goto error;
        }
        pycurl_closesocket_owner_copy_cb(dup->closesocket_owner,
                                         self->closesocket_owner);
        curl_easy_setopt(dup->handle, CURLOPT_CLOSESOCKETDATA,
                         dup->closesocket_owner);
    }
#endif
    if (self->sockopt_cb != NULL) {
        dup->sockopt_cb = Py_NewRef(self->sockopt_cb);
        curl_easy_setopt(dup->handle, CURLOPT_SOCKOPTDATA, dup);
    }
#ifdef HAVE_CURL_7_19_6_OPTS
    if (self->ssh_key_cb != NULL) {
        dup->ssh_key_cb = Py_NewRef(self->ssh_key_cb);
        curl_easy_setopt(dup->handle, CURLOPT_SSH_KEYDATA, dup);
    }
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 84, 0)
    if (self->ssh_hostkey_cb != NULL) {
        dup->ssh_hostkey_cb = Py_NewRef(self->ssh_hostkey_cb);
        curl_easy_setopt(dup->handle, CURLOPT_SSH_HOSTKEYDATA, dup);
    }
#endif
    if (self->seek_cb != NULL) {
        dup->seek_cb = Py_NewRef(self->seek_cb);
        curl_easy_setopt(dup->handle, CURLOPT_SEEKDATA, dup);
    }
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 80, 0)
    if (self->prereq_cb != NULL) {
        dup->prereq_cb = Py_NewRef(self->prereq_cb);
        curl_easy_setopt(dup->handle, CURLOPT_PREREQDATA, dup);
    }
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 21, 0)
    if (self->fnmatch_cb != NULL) {
        dup->fnmatch_cb = Py_NewRef(self->fnmatch_cb);
        curl_easy_setopt(dup->handle, CURLOPT_FNMATCH_DATA, dup);
    }
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 59, 0)
    if (self->resolver_start_cb != NULL) {
        dup->resolver_start_cb = Py_NewRef(self->resolver_start_cb);
        curl_easy_setopt(dup->handle, CURLOPT_RESOLVER_START_DATA, dup);
    }
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 64, 0)
    if (self->trailer_cb != NULL) {
        dup->trailer_cb = Py_NewRef(self->trailer_cb);
        curl_easy_setopt(dup->handle, CURLOPT_TRAILERDATA, dup);
    }
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 74, 0)
    if (self->hstsread_cb != NULL) {
        dup->hstsread_cb = Py_NewRef(self->hstsread_cb);
        curl_easy_setopt(dup->handle, CURLOPT_HSTSREADDATA, dup);
    }
    if (self->hstswrite_cb != NULL) {
        dup->hstswrite_cb = Py_NewRef(self->hstswrite_cb);
        curl_easy_setopt(dup->handle, CURLOPT_HSTSWRITEDATA, dup);
    }
#endif

    /* Assign and incref python file objects */
    dup->readdata_fp = Py_XNewRef(self->readdata_fp);
    dup->writedata_fp = Py_XNewRef(self->writedata_fp);
    dup->writeheader_fp = Py_XNewRef(self->writeheader_fp);

    /* Assign and incref postfields object */
    dup->postfields_obj = Py_XNewRef(self->postfields_obj);

    /* Assign and incref ca certs related references */
    dup->ca_certs_obj = Py_XNewRef(self->ca_certs_obj);
    if (dup->ca_certs_obj != NULL) {
        curl_easy_setopt(dup->handle, CURLOPT_SSL_CTX_DATA, dup);
    }

#ifndef HAVE_CURL_SETOPT_SLIST_COPY
    /* Assign and incref every curl_slist allocated by setopt */
    dup->httpheader = (CurlSlistObject *)Py_XNewRef((PyObject *)self->httpheader);
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 37, 0)
    dup->proxyheader = (CurlSlistObject *)Py_XNewRef((PyObject *)self->proxyheader);
#endif
    dup->http200aliases = (CurlSlistObject *)Py_XNewRef((PyObject *)self->http200aliases);
    dup->quote = (CurlSlistObject *)Py_XNewRef((PyObject *)self->quote);
    dup->postquote = (CurlSlistObject *)Py_XNewRef((PyObject *)self->postquote);
    dup->prequote = (CurlSlistObject *)Py_XNewRef((PyObject *)self->prequote);
    dup->telnetoptions = (CurlSlistObject *)Py_XNewRef((PyObject *)self->telnetoptions);
#ifdef HAVE_CURLOPT_RESOLVE
    dup->resolve = (CurlSlistObject *)Py_XNewRef((PyObject *)self->resolve);
#endif
#ifdef HAVE_CURL_7_20_0_OPTS
    dup->mail_rcpt = (CurlSlistObject *)Py_XNewRef((PyObject *)self->mail_rcpt);
#endif
#ifdef HAVE_CURLOPT_CONNECT_TO
    dup->connect_to = (CurlSlistObject *)Py_XNewRef((PyObject *)self->connect_to);
#endif
#endif

    /* Assign and incref httppost */
    dup->httppost = (CurlHttppostObject *)Py_XNewRef((PyObject *)self->httppost);
#ifdef HAVE_CURL_MIME
    dup->mimepost_obj = Py_XNewRef(self->mimepost_obj);

    if (self->mimepost_obj != NULL) {
        /*
         * libcurl duplicates curl_mime_data_cb userdata pointers as-is.
         * Add one logical owner reference for every duplicated easy handle so
         * free callbacks run exactly once on the final release path.
         */
        curlmime_duphandle_incref_data_cb_owners(self->mimepost_obj);
    }
#endif
#ifdef HAVE_CURLOPT_CURLU
    dup->curl_url = Py_XNewRef(self->curl_url);
#endif

    /* Success - return cloned object */
    return dup;

error:
    Py_CLEAR(dup->dict);
    Py_DECREF(dup);    /* this also closes dup->handle */
    PyErr_SetString(ErrorObject, "cloning curl failed");
    return NULL;
}


#ifdef HAVE_CURLOPT_CLOSESOCKETFUNCTION
PYCURL_INTERNAL int
pycurl_curl_ensure_closesocket_owner(CurlObject *self)
{
    CurlShareObject *share;
    int rc = 0;

    if (self->closesocket_owner != NULL) {
        return 0;
    }
    self->closesocket_owner = pycurl_closesocket_owner_new();
    if (self->closesocket_owner == NULL) {
        return -1;
    }
    if (self->multi_stack != NULL &&
        pycurl_closesocket_owners_add(self->multi_stack->closesocket_owners,
                                      self->closesocket_owner) != 0)
    {
        Py_CLEAR(self->closesocket_owner);
        return -1;
    }
    share = easy_get_share(self);
    if (share != NULL) {
        rc = share_join_closesocket_owner(share, self->closesocket_owner);
        Py_DECREF(share);
    }
    if (rc != 0) {
        Py_CLEAR(self->closesocket_owner);
        return -1;
    }
    return 0;
}
#endif


/* util function shared by close() and clear() */
PYCURL_INTERNAL void
util_curl_xdecref(CurlObject *self, int flags, CURL *handle)
{
    if (flags & PYCURL_MEMGROUP_ATTRDICT) {
        /* Decrement refcount for attributes dictionary. */
        Py_CLEAR(self->dict);
    }

    if (flags & PYCURL_MEMGROUP_MULTI) {
        /* multi_stack is borrowed; multi_weakref is owned */
        self->multi_stack = NULL;
        Py_CLEAR(self->multi_weakref);
    }

    if (flags & PYCURL_MEMGROUP_CALLBACK) {
        /* Decrement refcount for python callbacks. */
        Py_CLEAR(self->w_cb);
        Py_CLEAR(self->h_cb);
        Py_CLEAR(self->r_cb);
        Py_CLEAR(self->pro_cb);
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 32, 0)
        Py_CLEAR(self->xferinfo_cb);
#endif
        Py_CLEAR(self->debug_cb);
        Py_CLEAR(self->ioctl_cb);
        Py_CLEAR(self->seek_cb);
        Py_CLEAR(self->opensocket_cb);
        Py_CLEAR(self->sockopt_cb);
        Py_CLEAR(self->ssh_key_cb);
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 84, 0)
        Py_CLEAR(self->ssh_hostkey_cb);
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 80, 0)
        Py_CLEAR(self->prereq_cb);
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 21, 0)
        Py_CLEAR(self->fnmatch_cb);
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 59, 0)
        Py_CLEAR(self->resolver_start_cb);
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 64, 0)
        Py_CLEAR(self->trailer_cb);
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 74, 0)
        Py_CLEAR(self->hstsread_cb);
        Py_CLEAR(self->hstswrite_cb);
#endif
    }

    if (flags & PYCURL_MEMGROUP_FILE) {
        /* Decrement refcount for python file objects. */
        Py_CLEAR(self->readdata_fp);
        Py_CLEAR(self->writedata_fp);
        Py_CLEAR(self->writeheader_fp);
    }

    if (flags & PYCURL_MEMGROUP_POSTFIELDS) {
        /* Decrement refcount for postfields object */
        Py_CLEAR(self->postfields_obj);
    }

    if (flags & PYCURL_MEMGROUP_SHARE) {
        if (self->teardown != PYCURL_TEARDOWN_DEALLOC) {
            (void)share_detach_easy(self, handle);
        } else if (self->share != NULL) {
            /* No api_lock: close() cannot reach an easy being deallocated,
               and the thread deallocating it may hold that lock. */
            CurlShareObject *share = self->share;
            self->share = NULL;
            if (handle != NULL) {
                curl_easy_setopt(handle, CURLOPT_SHARE, NULL);
            }
            Py_DECREF(share);
        }
    }

    if (flags & PYCURL_MEMGROUP_HTTPPOST) {
        /* Decrement refcounts for httppost object. */
        Py_CLEAR(self->httppost);
    }

#ifdef HAVE_CURL_MIME
    if (flags & PYCURL_MEMGROUP_MIMEPOST) {
        if (self->mimepost_obj != NULL && handle != NULL) {
            (void)curl_easy_setopt(handle, CURLOPT_MIMEPOST, NULL);
        }
        /* Decrement refcounts for mimepost object. */
        Py_CLEAR(self->mimepost_obj);
    }
#endif

#ifdef HAVE_CURLOPT_CURLU
    if (flags & PYCURL_MEMGROUP_CURLU) {
        if (self->curl_url != NULL && handle != NULL) {
            (void)curl_easy_setopt(handle, CURLOPT_CURLU, NULL);
        }
        Py_CLEAR(self->curl_url);
    }
#endif

    if (flags & PYCURL_MEMGROUP_CACERTS) {
        /* Decrement refcounts for ca certs related references. */
        Py_CLEAR(self->ca_certs_obj);
    }

#ifndef HAVE_CURL_SETOPT_SLIST_COPY
    if (flags & PYCURL_MEMGROUP_SLIST) {
        /* Decrement refcounts for slist objects. */
        Py_CLEAR(self->httpheader);
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 37, 0)
        Py_CLEAR(self->proxyheader);
#endif
        Py_CLEAR(self->http200aliases);
        Py_CLEAR(self->quote);
        Py_CLEAR(self->postquote);
        Py_CLEAR(self->prequote);
        Py_CLEAR(self->telnetoptions);
#ifdef HAVE_CURLOPT_RESOLVE
        /* curl_easy_reset() leaves a pointer to this list behind.
           Fixed in 8.24.0: https://github.com/curl/curl/pull/23389 */
        if (self->resolve != NULL && handle != NULL) {
            (void)curl_easy_setopt(handle, CURLOPT_RESOLVE, NULL);
        }
        Py_CLEAR(self->resolve);
#endif
#ifdef HAVE_CURL_7_20_0_OPTS
        Py_CLEAR(self->mail_rcpt);
#endif
#ifdef HAVE_CURLOPT_CONNECT_TO
        Py_CLEAR(self->connect_to);
#endif
    }
#endif
}


static void
util_easy_detach_from_multi(CurlObject *self, CURL *easy_handle)
{
    CurlMultiObject *multi;
#ifdef HAVE_CURLOPT_CLOSESOCKETFUNCTION
    int scoped;
    int previous = 0;
#endif

    assert(self != NULL);

    multi = self->multi_stack;
    if (multi == NULL || multi->multi_handle == NULL || easy_handle == NULL) {
        return;
    }

    /* Allow threads because callbacks can be invoked */
#ifdef HAVE_CURLOPT_CLOSESOCKETFUNCTION
    scoped = pycurl_closesocket_owners_any(multi->closesocket_owners);
    if (scoped) {
        previous = pycurl_closesocket_teardown_enter(self->teardown);
    }
#endif
    PYCURL_BEGIN_ALLOW_THREADS_EASY
    (void) curl_multi_remove_handle(multi->multi_handle, easy_handle);
    PYCURL_END_ALLOW_THREADS_EASY
#ifdef HAVE_CURLOPT_CLOSESOCKETFUNCTION
    if (scoped) {
        pycurl_closesocket_teardown_leave(previous);
    }
#endif

    if (multi->easy_object_refs != NULL && PySet_Discard(multi->easy_object_refs, (PyObject *)self) < 0) {
        PyErr_Clear();
    }
}


static int
util_curl_close(CurlObject *self)
{
    CURL *handle;
#ifdef HAVE_CURLOPT_CLOSESOCKETFUNCTION
    int scoped;
    int previous = 0;
#endif

    /* Zero handle and thread-state to disallow any operations to be run
     * from now on */
    assert(self != NULL);
    assert(PyObject_IsInstance((PyObject *) self, (PyObject *) p_Curl_Type) == 1);
    handle = self->handle;
    if (handle == NULL) {
        /* Some paranoia assertions just to make sure the object
         * deallocation problem is finally really fixed... */
        assert(self->state == NULL);
        assert(self->multi_stack == NULL);
        assert(self->multi_weakref == NULL);
        assert(self->share == NULL);
        return 0;           /* already closed */
    }
    self->state = NULL;

    /* Decref multi stuff which uses this handle */
    if (self->multi_stack != NULL) {
        util_easy_detach_from_multi(self, handle);
    }
    util_curl_xdecref(self, PYCURL_MEMGROUP_MULTI, handle);
    /* Decref share which uses this handle */
    util_curl_xdecref(self, PYCURL_MEMGROUP_SHARE, handle);

    /* Cleanup curl handle - must be done without the gil */
#ifdef HAVE_CURLOPT_CLOSESOCKETFUNCTION
    scoped = self->closesocket_owner != NULL || self->closesocket_holds != NULL;
    if (scoped) {
        previous = pycurl_closesocket_teardown_enter(self->teardown);
    }
#endif
    PYCURL_BEGIN_ALLOW_THREADS
    curl_easy_cleanup(handle);
    PYCURL_END_ALLOW_THREADS
#ifdef HAVE_CURLOPT_CLOSESOCKETFUNCTION
    if (scoped) {
        pycurl_closesocket_teardown_leave(previous);
    }
#endif
    self->handle = NULL;
    handle = NULL;

    /* Decref easy related objects */
    util_curl_xdecref(self, PYCURL_MEMGROUP_EASY, handle);

#ifdef HAVE_CURLOPT_CLOSESOCKETFUNCTION
    Py_CLEAR(self->closesocket_owner);
    Py_CLEAR(self->closesocket_holds);
#endif

    return PyErr_Occurred() ? -1 : 0;
}


PYCURL_INTERNAL void
do_curl_finalize(PyObject *op)
{
    CurlObject *self = (CurlObject *)op;
    PYCURL_BEGIN_SAVE_EXC

    /* tp_finalize is reachable from Python as __del__(), so a running handle
       has to be refused here just as close() refuses it. The phase is left
       alone then: it belongs to the perform() or close() running this. */
    if (check_curl_state(self, PYCURL_REQUIRE_NOT_RUNNING, "__del__") != 0) {
        PyErr_WriteUnraisable(op);
    } else {
        self->teardown = PYCURL_TEARDOWN_FINALIZING;
        if (util_curl_close(self) < 0) {
            PyErr_WriteUnraisable(op);
        }
        self->teardown = PYCURL_TEARDOWN_NONE;
    }
    PYCURL_END_SAVE_EXC
}


PYCURL_INTERNAL void
do_curl_dealloc(CurlObject *self)
{
    PyObject *op = (PyObject *)self;
    PYCURL_BEGIN_SAVE_EXC

    PyObject_GC_UnTrack(self);
    Py_TRASHCAN_BEGIN(self, do_curl_dealloc);

    PyObject_GC_Track(self);
    if (PyObject_CallFinalizerFromDealloc(op) < 0) {
        goto resurrected;
    }
    PyObject_GC_UnTrack(self);

    if (self->weakreflist != NULL) {
        PyObject_ClearWeakRefs(op);
    }

    /* A subclass __del__ that does not call super() replaces our finalizer,
       so the handle can still be open here, with no Python allowed. */
    if (self->handle != NULL) {
        self->teardown = PYCURL_TEARDOWN_DEALLOC;
        (void)util_curl_close(self);
    }
    Py_CLEAR(self->dict);

    Curl_Type.tp_free(self);
resurrected:
    Py_TRASHCAN_END;

    if (PyErr_Occurred()) {
        PyErr_WriteUnraisable((PyObject *) &Curl_Type);
    }
    PYCURL_END_SAVE_EXC
}


static PyObject *
do_curl_close(CurlObject *self, PyObject *Py_UNUSED(ignored))
{
    int res;

    if (check_curl_state(self, PYCURL_REQUIRE_NOT_RUNNING, "close") != 0) {
        return NULL;
    }
    self->teardown = PYCURL_TEARDOWN_FINALIZING;
    res = util_curl_close(self);
    self->teardown = PYCURL_TEARDOWN_NONE;
    if (res < 0) {
        return NULL;
    }
    Py_RETURN_NONE;
}


static PyObject *do_curl_get_closed(CurlObject *self, void *Py_UNUSED(closure))
{
    if (self->handle == NULL) {
        Py_RETURN_TRUE;
    } else {
        Py_RETURN_FALSE;
    }
}


/* --------------- GC support --------------- */

/* Drop references that may have created reference cycles. */
PYCURL_INTERNAL int
do_curl_clear(CurlObject *self)
{
    assert(pycurl_get_thread_state(self) == NULL);
    util_curl_xdecref(self, PYCURL_MEMGROUP_ALL, self->handle);
    return 0;
}

/* Traverse all refcounted objects. */
PYCURL_INTERNAL int
do_curl_traverse(CurlObject *self, visitproc visit, void *arg)
{
    int err;
#undef VISIT
#define VISIT(v)    if ((v) != NULL && ((err = visit(v, arg)) != 0)) return err

    VISIT(self->dict);
    VISIT(self->multi_weakref);
    VISIT((PyObject *) self->share);

    VISIT(self->w_cb);
    VISIT(self->h_cb);
    VISIT(self->r_cb);
    VISIT(self->pro_cb);
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 32, 0)
    VISIT(self->xferinfo_cb);
#endif
    VISIT(self->debug_cb);
    VISIT(self->ioctl_cb);
    VISIT(self->seek_cb);
    VISIT(self->opensocket_cb);
#ifdef HAVE_CURLOPT_CLOSESOCKETFUNCTION
    VISIT(self->closesocket_owner);
    VISIT(self->closesocket_holds);
#endif
    VISIT(self->sockopt_cb);
    VISIT(self->ssh_key_cb);
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 84, 0)
    VISIT(self->ssh_hostkey_cb);
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 80, 0)
    VISIT(self->prereq_cb);
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 21, 0)
    VISIT(self->fnmatch_cb);
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 59, 0)
    VISIT(self->resolver_start_cb);
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 64, 0)
    VISIT(self->trailer_cb);
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 74, 0)
    VISIT(self->hstsread_cb);
    VISIT(self->hstswrite_cb);
#endif

    VISIT(self->readdata_fp);
    VISIT(self->writedata_fp);
    VISIT(self->writeheader_fp);

    VISIT(self->postfields_obj);

#ifdef HAVE_CURL_MIME
    VISIT(self->mimepost_obj);
#endif
#ifdef HAVE_CURLOPT_CURLU
    VISIT(self->curl_url);
#endif

    VISIT(self->ca_certs_obj);

#ifndef HAVE_CURL_SETOPT_SLIST_COPY
    VISIT((PyObject *) self->httpheader);
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 37, 0)
    VISIT((PyObject *) self->proxyheader);
#endif
    VISIT((PyObject *) self->http200aliases);
    VISIT((PyObject *) self->quote);
    VISIT((PyObject *) self->postquote);
    VISIT((PyObject *) self->prequote);
    VISIT((PyObject *) self->telnetoptions);
#ifdef HAVE_CURLOPT_RESOLVE
    VISIT((PyObject *) self->resolve);
#endif
#ifdef HAVE_CURL_7_20_0_OPTS
    VISIT((PyObject *) self->mail_rcpt);
#endif
#ifdef HAVE_CURLOPT_CONNECT_TO
    VISIT((PyObject *) self->connect_to);
#endif
#endif

    VISIT((PyObject *) self->httppost);

    return 0;
#undef VISIT
}


/* ------------------------ reset ------------------------ */

static PyObject*
do_curl_reset(CurlObject *self, PyObject *Py_UNUSED(ignored))
{
    int res;

    if (check_curl_state(self, PYCURL_REQUIRE_HANDLE | PYCURL_REQUIRE_NOT_RUNNING, "reset") != 0) {
        return NULL;
    }

#if defined(HAVE_CURL_MIME) && LIBCURL_VERSION_NUM < MAKE_LIBCURL_VERSION(7, 58, 0)
    /* curl_easy_reset() unlinks the mime only since libcurl 7.58.0. Until then
       the mime of a duplicate is linked to the original, which still needs it. */
    if (self->mimepost_obj != NULL &&
        ((CurlMimeObject *)self->mimepost_obj)->curl == self)
    {
        (void)curl_easy_setopt(self->handle, CURLOPT_MIMEPOST, NULL);
    }
#endif
    curl_easy_reset(self->handle);

    /* Decref easy interface related objects. The mime goes first, without the
       handle, because unsetting MIMEPOST would select POST. */
    util_curl_xdecref(self, PYCURL_MEMGROUP_MIMEPOST, NULL);
    util_curl_xdecref(self, PYCURL_MEMGROUP_EASY, self->handle);

#ifdef HAVE_CURLOPT_CLOSESOCKETFUNCTION
    if (self->closesocket_owner != NULL) {
        pycurl_closesocket_owner_set_cb(self->closesocket_owner, NULL);
    }
#endif

    res = util_curl_init(self);
    if (res < 0) {
        /* util_curl_init failed to re-set the default options; the libcurl
         * handle is in an inconsistent state. Close it so subsequent calls
         * fail predictably instead of crashing on NULL derefs inside libcurl. */
        (void)util_curl_close(self);
        PyErr_SetString(ErrorObject, "resetting curl failed");
        return NULL;
    }

    Py_RETURN_NONE;
}


static PyObject *do_curl_getstate(CurlObject *self, PyObject *Py_UNUSED(ignored))
{
    PyErr_SetString(PyExc_TypeError, "Curl objects do not support serialization");
    return NULL;
}


static PyObject *do_curl_setstate(CurlObject *self, PyObject *args)
{
    PyErr_SetString(PyExc_TypeError, "Curl objects do not support deserialization");
    return NULL;
}


static PyObject *do_curl_enter(CurlObject *self, PyObject *Py_UNUSED(ignored))
{
    Py_INCREF(self);
    return (PyObject *)self;
}


static PyObject *
do_curl_multi(CurlObject *self, PyObject *Py_UNUSED(ignored))
{
    PyObject *obj = NULL;;

    assert_curl_state(self);

    if (self->multi_weakref == NULL) {
        Py_RETURN_NONE;
    }

#if PY_VERSION_HEX >= 0x030D0000  /* Python 3.13+ */
    {
        int rc = PyWeakref_GetRef(self->multi_weakref, &obj);
        if (rc < 0) {
            return NULL;
        }
        if (rc == 0 || obj == NULL) {
            Py_RETURN_NONE;
        }
    }
#else
    obj = PyWeakref_GetObject(self->multi_weakref);
    if (obj == Py_None) {
        Py_RETURN_NONE;
    }
    Py_INCREF(obj);
#endif

    if (!PyObject_IsInstance(obj, (PyObject *)p_CurlMulti_Type)) {
        Py_DECREF(obj);
        PyErr_SetString(PyExc_TypeError, "multi object is not a CurlMulti");
        return NULL;
    }

    return obj;
}


static PyObject *
do_curl_share(CurlObject *self, PyObject *Py_UNUSED(ignored))
{
    CurlShareObject *share;

    assert_curl_state(self);

    share = easy_get_share(self);
    if (share == NULL) {
        Py_RETURN_NONE;
    }

    if (!PyObject_IsInstance((PyObject *)share, (PyObject *)p_CurlShare_Type)) {
        Py_DECREF(share);
        PyErr_SetString(PyExc_TypeError, "share object is not a CurlShare");
        return NULL;
    }

    return (PyObject *)share;
}


/*************************************************************************
// type definitions
**************************************************************************/

/* --------------- methods --------------- */

PYCURL_INTERNAL PyMethodDef curlobject_methods[] = {
    {"close", (PyCFunction)do_curl_close, METH_NOARGS, curl_close_doc},
    {"duphandle", (PyCFunction)do_curl_duphandle, METH_NOARGS, curl_duphandle_doc},
    {"errstr", (PyCFunction)do_curl_errstr, METH_NOARGS, curl_errstr_doc},
    {"errstr_raw", (PyCFunction)do_curl_errstr_raw, METH_NOARGS, curl_errstr_raw_doc},
    {"getinfo", (PyCFunction)do_curl_getinfo, METH_VARARGS, curl_getinfo_doc},
    {"getinfo_raw", (PyCFunction)do_curl_getinfo_raw, METH_VARARGS, curl_getinfo_raw_doc},
    {"multi", (PyCFunction)do_curl_multi, METH_NOARGS, curl_multi_doc},
    {"pause", (PyCFunction)do_curl_pause, METH_VARARGS, curl_pause_doc},
    {"perform", (PyCFunction)do_curl_perform, METH_NOARGS, curl_perform_doc},
    {"perform_rb", (PyCFunction)do_curl_perform_rb, METH_NOARGS, curl_perform_rb_doc},
    {"perform_rs", (PyCFunction)do_curl_perform_rs, METH_NOARGS, curl_perform_rs_doc},
    {"recv", (PyCFunction)do_curl_recv, METH_VARARGS, curl_recv_doc},
    {"recv_into", (PyCFunction)do_curl_recv_into, METH_VARARGS | METH_KEYWORDS, curl_recv_into_doc},
    {"reset", (PyCFunction)do_curl_reset, METH_NOARGS, curl_reset_doc},
    {"send", (PyCFunction)do_curl_send, METH_VARARGS, curl_send_doc},
    {"setopt", (PyCFunction)do_curl_setopt, METH_VARARGS | METH_KEYWORDS, curl_setopt_doc},
    {"setopt_string", (PyCFunction)do_curl_setopt_string, METH_VARARGS, curl_setopt_string_doc},
    {"share", (PyCFunction)do_curl_share, METH_NOARGS, curl_share_doc},
    {"unpause", (PyCFunction)do_curl_unpause, METH_NOARGS, curl_unpause_doc},
    {"unsetopt", (PyCFunction)do_curl_unsetopt, METH_VARARGS, curl_unsetopt_doc},
#if defined(HAVE_CURL_OPENSSL)
    {"set_ca_certs", (PyCFunction)do_curl_set_ca_certs, METH_VARARGS, curl_set_ca_certs_doc},
#endif
#ifdef HAVE_CURL_WEBSOCKETS
    {"ws_send", (PyCFunction)do_curl_ws_send, METH_VARARGS | METH_KEYWORDS, curl_ws_send_doc},
    {"ws_recv", (PyCFunction)do_curl_ws_recv, METH_VARARGS, curl_ws_recv_doc},
    {"ws_recv_into", (PyCFunction)do_curl_ws_recv_into, METH_VARARGS | METH_KEYWORDS, curl_ws_recv_into_doc},
    {"ws_meta", (PyCFunction)do_curl_ws_meta, METH_NOARGS, curl_ws_meta_doc},
    {"ws_close", (PyCFunction)do_curl_ws_close, METH_VARARGS | METH_KEYWORDS, curl_ws_close_doc},
#endif
    {"__getstate__", (PyCFunction)do_curl_getstate, METH_NOARGS, NULL},
    {"__setstate__", (PyCFunction)do_curl_setstate, METH_VARARGS, NULL},
    {"__enter__", (PyCFunction)do_curl_enter, METH_NOARGS, NULL},
    {"__exit__", (PyCFunction)do_curl_close, METH_VARARGS, NULL},
    {NULL, NULL, 0, NULL}
};


/* --------------- getsets --------------- */

PYCURL_INTERNAL PyGetSetDef curlobject_getsets[] = {
    {"closed", (getter)do_curl_get_closed, NULL, curl_closed_doc, NULL},
    {NULL, NULL, NULL, NULL, NULL}
};


/* --------------- setattr/getattr --------------- */


PYCURL_INTERNAL PyObject *
do_curl_getattro(PyObject *o, PyObject *n)
{
    PyObject *v = PyObject_GenericGetAttr(o, n);
    if( !v && PyErr_ExceptionMatches(PyExc_AttributeError) )
    {
        PyErr_Clear();
        v = my_getattro(o, n, ((CurlObject *)o)->dict,
                        curlobject_constants, curlobject_methods);
    }
    return v;
}

PYCURL_INTERNAL int
do_curl_setattro(PyObject *o, PyObject *name, PyObject *v)
{
    assert_curl_state((CurlObject *)o);
    return my_setattro(&((CurlObject *)o)->dict, name, v);
}

PYCURL_INTERNAL PyTypeObject Curl_Type = {
    PyVarObject_HEAD_INIT(NULL, 0)
    "pycurl.Curl",              /* tp_name */
    sizeof(CurlObject),         /* tp_basicsize */
    0,                          /* tp_itemsize */
    (destructor)do_curl_dealloc, /* tp_dealloc */
    0,                          /* tp_print */
    0,                          /* tp_getattr */
    0,                          /* tp_setattr */
    0,                          /* tp_reserved */
    0,                          /* tp_repr */
    0,                          /* tp_as_number */
    0,                          /* tp_as_sequence */
    0,                          /* tp_as_mapping */
    0,                          /* tp_hash  */
    0,                          /* tp_call */
    0,                          /* tp_str */
    (getattrofunc)do_curl_getattro, /* tp_getattro */
    (setattrofunc)do_curl_setattro, /* tp_setattro */
    0,                          /* tp_as_buffer */
    PYCURL_TYPE_FLAGS,          /* tp_flags */
    curl_doc,                   /* tp_doc */
    (traverseproc)do_curl_traverse, /* tp_traverse */
    (inquiry)do_curl_clear,     /* tp_clear */
    0,                          /* tp_richcompare */
    offsetof(CurlObject, weakreflist), /* tp_weaklistoffset */
    0,                          /* tp_iter */
    0,                          /* tp_iternext */
    curlobject_methods,         /* tp_methods */
    0,                          /* tp_members */
    curlobject_getsets,         /* tp_getset */
    0,                          /* tp_base */
    0,                          /* tp_dict */
    0,                          /* tp_descr_get */
    0,                          /* tp_descr_set */
    0,                          /* tp_dictoffset */
    0,                          /* tp_init */
    PyType_GenericAlloc,        /* tp_alloc */
    (newfunc)do_curl_new,       /* tp_new */
    PyObject_GC_Del,            /* tp_free */
    0,                          /* tp_is_gc */
    0,                          /* tp_bases */
    0,                          /* tp_mro */
    0,                          /* tp_cache */
    0,                          /* tp_subclasses */
    0,                          /* tp_weaklist */
    0,                          /* tp_del */
    0,                          /* tp_version_tag */
    do_curl_finalize,           /* tp_finalize */
};

/* vi:ts=4:et:nowrap
 */
