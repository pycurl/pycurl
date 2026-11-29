#include "pycurl.h"


PYCURL_INTERNAL struct curl_slist *
pycurl_list_or_tuple_to_slist(int which, PyObject *obj, Py_ssize_t len)
{
    struct curl_slist *slist = NULL;
    Py_ssize_t i;

    for (i = 0; i < len; i++) {
        PyObject *listitem = PyListOrTuple_GetItem(obj, i, which);
        struct curl_slist *nlist;
        char *str;
        PyObject *sencoded_obj;

        if (!PyText_Check(listitem)) {
            curl_slist_free_all(slist);
            PyErr_SetString(PyExc_TypeError, "list items must be byte strings or Unicode strings with ASCII code points only");
            return NULL;
        }
        /* INFO: curl_slist_append() internally does strdup() the data, so
         * no embedded NUL characters allowed here. */
        str = PyText_AsString_NoNUL(listitem, &sencoded_obj);
        if (str == NULL) {
            curl_slist_free_all(slist);
            return NULL;
        }
        nlist = curl_slist_append(slist, str);
        Py_XDECREF(sencoded_obj);
        if (nlist == NULL || nlist->data == NULL) {
            curl_slist_free_all(slist);
            PyErr_NoMemory();
            return NULL;
        }
        slist = nlist;
    }
    return slist;
}


static PyObject *
util_curl_unsetopt(CurlObject *self, int option)
{
    int res;
    CurlShareObject *share;

#define SETOPT2(o,x) \
    if ((res = curl_easy_setopt(self->handle, (o), (x))) != CURLE_OK) goto error
#define SETOPT(x)   SETOPT2((CURLoption)option, (x))
#define CLEAR_OBJECT(object_option, object_field) \
    case object_option: \
        if ((res = curl_easy_setopt(self->handle, object_option, NULL)) != CURLE_OK) \
            goto error; \
        Py_CLEAR(object_field); \
        break
#define CLEAR_CALLBACK(callback_option, data_option, callback_field) \
    case callback_option: \
        if ((res = curl_easy_setopt(self->handle, callback_option, NULL)) != CURLE_OK) \
            goto error; \
        if ((res = curl_easy_setopt(self->handle, data_option, NULL)) != CURLE_OK) \
            goto error; \
        Py_CLEAR(callback_field); \
        break

    /* FIXME: implement more options. Have to carefully check lib/url.c in the
     *   libcurl source code to see if it's actually safe to simply
     *   unset the option. */
    switch (option)
    {
    case CURLOPT_SHARE:
        share = self->share;
        SETOPT((CURLSH *) NULL);
        if (share != NULL) {
            share_unregister_easy(share, self);
            Py_DECREF(share);
            self->share = NULL;
        }
        break;
    case CURLOPT_INFILESIZE:
        SETOPT((long) -1);
        break;
    case CURLOPT_WRITEHEADER:
        SETOPT((void *) 0);
        Py_CLEAR(self->writeheader_fp);
        break;
    case CURLOPT_CAINFO:
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 77, 0)
    case CURLOPT_CAINFO_BLOB:
#endif
    case CURLOPT_CAPATH:
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 71, 0)
    case CURLOPT_SSLCERT_BLOB:
    case CURLOPT_SSLKEY_BLOB:
    case CURLOPT_ISSUERCERT_BLOB:
#endif
    case CURLOPT_COOKIE:
    case CURLOPT_COOKIEJAR:
    case CURLOPT_CUSTOMREQUEST:
PYCURL_IGNORE_DEPRECATED_BEGIN
    case CURLOPT_EGDSOCKET:
PYCURL_IGNORE_DEPRECATED_END
    case CURLOPT_ENCODING:
    case CURLOPT_FTPPORT:
    case CURLOPT_PROXYUSERPWD:
#ifdef HAVE_CURLOPT_PROXYUSERNAME
    case CURLOPT_PROXYUSERNAME:
    case CURLOPT_PROXYPASSWORD:
#endif
PYCURL_IGNORE_DEPRECATED_BEGIN
    case CURLOPT_RANDOM_FILE:
PYCURL_IGNORE_DEPRECATED_END
    case CURLOPT_SSL_CIPHER_LIST:
    case CURLOPT_USERPWD:
#ifdef HAVE_CURLOPT_USERNAME
    case CURLOPT_USERNAME:
    case CURLOPT_PASSWORD:
#endif
    case CURLOPT_RANGE:
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 10, 0)
    /* added by 0ff89b9c3c02a911e1e5ea9a4182c373a6e0f1c7 */
    case CURLOPT_PROXY:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 43, 0)
    case CURLOPT_SERVICE_NAME:
    case CURLOPT_PROXY_SERVICE_NAME:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 52, 0)
    case CURLOPT_PROXY_CAPATH:
    case CURLOPT_PROXY_CAINFO:
    case CURLOPT_PRE_PROXY:
    case CURLOPT_PROXY_SSLCERT:
    case CURLOPT_PROXY_SSLCERTTYPE:
    case CURLOPT_PROXY_SSLKEY:
    case CURLOPT_PROXY_SSLKEYTYPE:
    case CURLOPT_PROXY_SSL_CIPHER_LIST:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 77, 0)
    case CURLOPT_PROXY_CAINFO_BLOB:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 71, 0)
    case CURLOPT_PROXY_SSLCERT_BLOB:
    case CURLOPT_PROXY_SSLKEY_BLOB:
    case CURLOPT_PROXY_ISSUERCERT_BLOB:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 73, 0)
    case CURLOPT_SSL_EC_CURVES:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 74, 0)
    case CURLOPT_HSTS:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(8, 14, 0)
    case CURLOPT_SSL_SIGNATURE_ALGORITHMS:
#endif
        SETOPT((char *) NULL);
        break;

#ifdef HAVE_CURLOPT_CERTINFO
    case CURLOPT_CERTINFO:
        SETOPT((long) 0);
        break;
#endif

    CLEAR_OBJECT(CURLOPT_HTTPHEADER, self->httpheader);
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 37, 0)
    CLEAR_OBJECT(CURLOPT_PROXYHEADER, self->proxyheader);
#endif
    CLEAR_OBJECT(CURLOPT_HTTP200ALIASES, self->http200aliases);
    CLEAR_OBJECT(CURLOPT_QUOTE, self->quote);
    CLEAR_OBJECT(CURLOPT_POSTQUOTE, self->postquote);
    CLEAR_OBJECT(CURLOPT_PREQUOTE, self->prequote);
    CLEAR_OBJECT(CURLOPT_TELNETOPTIONS, self->telnetoptions);
#ifdef HAVE_CURLOPT_RESOLVE
    CLEAR_OBJECT(CURLOPT_RESOLVE, self->resolve);
#endif
#ifdef HAVE_CURL_7_20_0_OPTS
    CLEAR_OBJECT(CURLOPT_MAIL_RCPT, self->mail_rcpt);
#endif
#ifdef HAVE_CURLOPT_CONNECT_TO
    CLEAR_OBJECT(CURLOPT_CONNECT_TO, self->connect_to);
#endif
    /* FIXME: what about data->set.httpreq ?? */
PYCURL_IGNORE_DEPRECATED_BEGIN
    CLEAR_OBJECT(CURLOPT_HTTPPOST, self->httppost);
PYCURL_IGNORE_DEPRECATED_END
#ifdef HAVE_CURL_MIME
    case CURLOPT_MIMEPOST:
        if ((res = curl_easy_setopt(self->handle, CURLOPT_MIMEPOST, NULL)) != CURLE_OK)
            goto error;
        Py_CLEAR(self->mimepost_obj);
        break;
#endif
#ifdef HAVE_CURLOPT_CURLU
    CLEAR_OBJECT(CURLOPT_CURLU, self->curl_url);
#endif

    /* "If you do not use a write callback, you must make pointer a 'FILE*'
     * as libcurl passes this to fwrite(3) when writing data" (default: stdout)
     */
    case CURLOPT_WRITEFUNCTION:
        SETOPT(NULL);
        if ((res = curl_easy_setopt(self->handle, CURLOPT_WRITEDATA, stdout)) != CURLE_OK)
            goto error;
        Py_CLEAR(self->w_cb);
        break;

    /* Same for READFUNCTION, with stdin as the default */
    case CURLOPT_READFUNCTION:
        SETOPT(NULL);
        if ((res = curl_easy_setopt(self->handle, CURLOPT_READDATA, stdin)) != CURLE_OK)
            goto error;
        Py_CLEAR(self->r_cb);
        break;

    CLEAR_CALLBACK(CURLOPT_HEADERFUNCTION, CURLOPT_WRITEHEADER, self->h_cb);
PYCURL_IGNORE_DEPRECATED_BEGIN
    CLEAR_CALLBACK(CURLOPT_PROGRESSFUNCTION, CURLOPT_PROGRESSDATA, self->pro_cb);
PYCURL_IGNORE_DEPRECATED_END
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 32, 0)
    CLEAR_CALLBACK(CURLOPT_XFERINFOFUNCTION, CURLOPT_XFERINFODATA, self->xferinfo_cb);
#endif
    CLEAR_CALLBACK(CURLOPT_DEBUGFUNCTION, CURLOPT_DEBUGDATA, self->debug_cb);
PYCURL_IGNORE_DEPRECATED_BEGIN
    CLEAR_CALLBACK(CURLOPT_IOCTLFUNCTION, CURLOPT_IOCTLDATA, self->ioctl_cb);
PYCURL_IGNORE_DEPRECATED_END
    CLEAR_CALLBACK(CURLOPT_OPENSOCKETFUNCTION, CURLOPT_OPENSOCKETDATA, self->opensocket_cb);
#ifdef HAVE_CURLOPT_CLOSESOCKETFUNCTION
    case CURLOPT_CLOSESOCKETFUNCTION:
        if ((res = curl_easy_setopt(self->handle, CURLOPT_CLOSESOCKETFUNCTION, NULL)) != CURLE_OK) {
            goto error;
        }
        if ((res = curl_easy_setopt(self->handle, CURLOPT_CLOSESOCKETDATA, NULL)) != CURLE_OK) {
            goto error;
        }
        if (self->closesocket_owner != NULL) {
            pycurl_closesocket_owner_set_cb(self->closesocket_owner, NULL);
        }
        break;
#endif
    CLEAR_CALLBACK(CURLOPT_SOCKOPTFUNCTION, CURLOPT_SOCKOPTDATA, self->sockopt_cb);
#ifdef HAVE_CURL_7_19_6_OPTS
    CLEAR_CALLBACK(CURLOPT_SSH_KEYFUNCTION, CURLOPT_SSH_KEYDATA, self->ssh_key_cb);
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 84, 0)
    CLEAR_CALLBACK(CURLOPT_SSH_HOSTKEYFUNCTION, CURLOPT_SSH_HOSTKEYDATA, self->ssh_hostkey_cb);
#endif
    CLEAR_CALLBACK(CURLOPT_SEEKFUNCTION, CURLOPT_SEEKDATA, self->seek_cb);
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 80, 0)
    CLEAR_CALLBACK(CURLOPT_PREREQFUNCTION, CURLOPT_PREREQDATA, self->prereq_cb);
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 21, 0)
    CLEAR_CALLBACK(CURLOPT_FNMATCH_FUNCTION, CURLOPT_FNMATCH_DATA, self->fnmatch_cb);
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 59, 0)
    CLEAR_CALLBACK(CURLOPT_RESOLVER_START_FUNCTION, CURLOPT_RESOLVER_START_DATA, self->resolver_start_cb);
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 64, 0)
    CLEAR_CALLBACK(CURLOPT_TRAILERFUNCTION, CURLOPT_TRAILERDATA, self->trailer_cb);
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 74, 0)
    CLEAR_CALLBACK(CURLOPT_HSTSREADFUNCTION, CURLOPT_HSTSREADDATA, self->hstsread_cb);
    CLEAR_CALLBACK(CURLOPT_HSTSWRITEFUNCTION, CURLOPT_HSTSWRITEDATA, self->hstswrite_cb);
#endif

    /* info: we explicitly list unsupported options here */
    case CURLOPT_COOKIEFILE:
    default:
        PyErr_SetString(PyExc_TypeError, "unsetopt() is not supported for this option");
        return NULL;
    }

    Py_RETURN_NONE;

error:
    CURLERROR_RETVAL();

#undef SETOPT
#undef SETOPT2
#undef CLEAR_CALLBACK
}


PYCURL_INTERNAL PyObject *
do_curl_unsetopt(CurlObject *self, PyObject *args)
{
    int option;

    if (!PyArg_ParseTuple(args, "i:unsetopt", &option)) {
        return NULL;
    }
    if (check_curl_state(self, PYCURL_REQUIRE_HANDLE | PYCURL_REQUIRE_NOT_RUNNING, "unsetopt") != 0) {
        return NULL;
    }

    /* early checks of option value */
    if (option <= 0)
        goto error;
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 71, 0)
    if (option >= (int)CURLOPTTYPE_BLOB + OPTIONS_SIZE)
        goto error;
#else
    if (option >= (int)CURLOPTTYPE_OFF_T + OPTIONS_SIZE)
        goto error;
#endif
    if (option % 10000 >= OPTIONS_SIZE)
        goto error;

    return util_curl_unsetopt(self, option);

error:
    PyErr_SetString(PyExc_TypeError, "invalid arguments to unsetopt");
    return NULL;
}


#ifdef CURLOPTTYPE_BLOB
/* CURL_BLOB_COPY makes libcurl copy the data, so the buffer only has to stay
   valid across curl_easy_setopt(). */
static PyObject *
do_curl_setopt_blob(CurlObject *self, int option, PyObject *obj)
{
    struct curl_blob curlblob;
    PyObject *encoded_obj = NULL;
    Py_buffer view;
    int view_active = 0;
    char *str;
    Py_ssize_t len;
    int res;

    if (PyText_OrBuffer_AsStringAndSize(obj, &str, &len, &encoded_obj,
            &view, &view_active, "blob option value") != 0) {
        return NULL;
    }

    curlblob.data = str;
    curlblob.len = len;
    curlblob.flags = CURL_BLOB_COPY;

    res = curl_easy_setopt(self->handle, (CURLoption)option, &curlblob);

    if (view_active) {
        PyBuffer_Release(&view);
    }
    Py_XDECREF(encoded_obj);

    if (res != CURLE_OK) {
        CURLERROR_RETVAL();
    }
    Py_RETURN_NONE;
}
#endif


static PyObject *
do_curl_setopt_postfieldsize(CurlObject *self, curl_off_t size)
{
    CURLcode res;

    if (self->postfields_obj != NULL) {
        curl_off_t len = (curl_off_t)PyBytes_GET_SIZE(self->postfields_obj);

        /* -1 makes libcurl use strlen(), which stops at the first NUL byte */
        if (size == -1) {
            size = len;
        }
        /* libcurl reads POSTFIELDSIZE bytes from the POST data without
           checking them, so a larger size sends whatever memory follows it. */
        if (size > len) {
            PyErr_Format(PyExc_ValueError,
                "POSTFIELDSIZE %lld exceeds the %lld bytes of POST data that are set",
                (long long)size, (long long)len);
            return NULL;
        }
    }
    res = curl_easy_setopt(self->handle, CURLOPT_POSTFIELDSIZE_LARGE, size);
    if (res != CURLE_OK) {
        CURLERROR_RETVAL();
    }
    Py_RETURN_NONE;
}


static PyObject *
do_curl_setopt_string_impl(CurlObject *self, int option, PyObject *obj)
{
    char *str = NULL;
    Py_ssize_t len = -1;
    PyObject *encoded_obj;
    int res;

    /* Check that the option specified a string as well as the input */
    switch (option) {
PYCURL_IGNORE_DEPRECATED_BEGIN
    case CURLOPT_EGDSOCKET:
    case CURLOPT_KRBLEVEL:
    case CURLOPT_RANDOM_FILE:
#ifdef HAVE_CURL_7_19_4_OPTS
    case CURLOPT_SOCKS5_GSSAPI_SERVICE:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 21, 4)
    case CURLOPT_TLSAUTH_TYPE:
    case CURLOPT_TLSAUTH_USERNAME:
    case CURLOPT_TLSAUTH_PASSWORD:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 52, 0)
    case CURLOPT_PROXY_TLSAUTH_TYPE:
    case CURLOPT_PROXY_TLSAUTH_USERNAME:
    case CURLOPT_PROXY_TLSAUTH_PASSWORD:
#endif
PYCURL_IGNORE_DEPRECATED_END
        if (PyErr_WarnEx(PyExc_DeprecationWarning, "setopt option is deprecated", 1) != 0) {
            return NULL;
        }
    case CURLOPT_CAINFO:
    case CURLOPT_CAPATH:
    case CURLOPT_COOKIE:
    case CURLOPT_COOKIEFILE:
    case CURLOPT_COOKIELIST:
    case CURLOPT_COOKIEJAR:
    case CURLOPT_CUSTOMREQUEST:
    /* use CURLOPT_ENCODING instead of CURLOPT_ACCEPT_ENCODING
    for compatibility with older libcurls */
    case CURLOPT_ENCODING:
    case CURLOPT_FTPPORT:
    case CURLOPT_INTERFACE:
    case CURLOPT_KEYPASSWD:
    case CURLOPT_NETRC_FILE:
    case CURLOPT_PROXY:
    case CURLOPT_PROXYUSERPWD:
#ifdef HAVE_CURLOPT_PROXYUSERNAME
    case CURLOPT_PROXYUSERNAME:
    case CURLOPT_PROXYPASSWORD:
#endif
    case CURLOPT_RANGE:
    case CURLOPT_REFERER:
    case CURLOPT_SSLCERT:
    case CURLOPT_SSLCERTTYPE:
    case CURLOPT_SSLENGINE:
    case CURLOPT_SSLKEY:
    case CURLOPT_SSLKEYTYPE:
    case CURLOPT_SSL_CIPHER_LIST:
    case CURLOPT_URL:
    case CURLOPT_USERAGENT:
    case CURLOPT_USERPWD:
#ifdef HAVE_CURLOPT_USERNAME
    case CURLOPT_USERNAME:
    case CURLOPT_PASSWORD:
#endif
    case CURLOPT_FTP_ALTERNATIVE_TO_USER:
    case CURLOPT_SSH_PUBLIC_KEYFILE:
    case CURLOPT_SSH_PRIVATE_KEYFILE:
    case CURLOPT_SSH_HOST_PUBLIC_KEY_MD5:
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 80, 0)
    case CURLOPT_SSH_HOST_PUBLIC_KEY_SHA256:
#endif
    case CURLOPT_CRLFILE:
    case CURLOPT_ISSUERCERT:
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 20, 0)
    case CURLOPT_RTSP_STREAM_URI:
    case CURLOPT_RTSP_SESSION_ID:
    case CURLOPT_RTSP_TRANSPORT:
#endif
#ifdef HAVE_CURLOPT_DNS_SERVERS
    case CURLOPT_DNS_SERVERS:
#endif
#ifdef HAVE_CURLOPT_NOPROXY
    case CURLOPT_NOPROXY:
#endif
#ifdef HAVE_CURL_7_19_6_OPTS
    case CURLOPT_SSH_KNOWNHOSTS:
#endif
#ifdef HAVE_CURL_7_20_0_OPTS
    case CURLOPT_MAIL_FROM:
#endif
#ifdef HAVE_CURL_7_25_0_OPTS
    case CURLOPT_MAIL_AUTH:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 39, 0)
    case CURLOPT_PINNEDPUBLICKEY:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 43, 0)
    case CURLOPT_SERVICE_NAME:
    case CURLOPT_PROXY_SERVICE_NAME:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 21, 0)
    case CURLOPT_WILDCARDMATCH:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 40, 0)
    case CURLOPT_UNIX_SOCKET_PATH:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 45, 0)
    case CURLOPT_DEFAULT_PROTOCOL:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 34, 0)
    case CURLOPT_LOGIN_OPTIONS:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 33, 0)
    case CURLOPT_XOAUTH2_BEARER:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 52, 0)
    case CURLOPT_PROXY_CAPATH:
    case CURLOPT_PROXY_CAINFO:
    case CURLOPT_PROXY_CRLFILE:
    case CURLOPT_PRE_PROXY:
    case CURLOPT_PROXY_SSLCERT:
    case CURLOPT_PROXY_SSLCERTTYPE:
    case CURLOPT_PROXY_SSLKEY:
    case CURLOPT_PROXY_SSLKEYTYPE:
    case CURLOPT_PROXY_KEYPASSWD:
    case CURLOPT_PROXY_PINNEDPUBLICKEY:
    case CURLOPT_PROXY_SSL_CIPHER_LIST:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 55, 0)
    case CURLOPT_REQUEST_TARGET:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 61, 0)
    case CURLOPT_TLS13_CIPHERS:
    case CURLOPT_PROXY_TLS13_CIPHERS:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 62, 0)
    case CURLOPT_DOH_URL:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 71, 0)
    case CURLOPT_PROXY_ISSUERCERT:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 73, 0)
    case CURLOPT_SSL_EC_CURVES:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 74, 0)
    case CURLOPT_HSTS:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 75, 0)
    case CURLOPT_AWS_SIGV4:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(8, 2, 0)
    case CURLOPT_HAPROXY_CLIENT_IP:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(8, 8, 0)
    case CURLOPT_ECH:
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(8, 14, 0)
    case CURLOPT_SSL_SIGNATURE_ALGORITHMS:
#endif
        str = PyText_AsString_NoNUL(obj, &encoded_obj);
        if (str == NULL)
            return NULL;
        break;
    case CURLOPT_POSTFIELDS:
    case CURLOPT_COPYPOSTFIELDS:
        if (PyText_AsStringAndSize(obj, &str, &len, &encoded_obj) != 0)
            return NULL;
        /* The value is an immutable bytes object that is kept alive below, so
           libcurl's copy would add nothing but its quirks: it copies a stale
           POSTFIELDSIZE worth of bytes, and drops the copy when the size grows,
           after which the body is read from stdin. */
        option = CURLOPT_POSTFIELDS;
        /* automatically set POSTFIELDSIZE */
        if (len <= INT_MAX) {
            res = curl_easy_setopt(self->handle, CURLOPT_POSTFIELDSIZE, (long)len);
        } else {
            res = curl_easy_setopt(self->handle, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)len);
        }
        if (res != CURLE_OK) {
            Py_XDECREF(encoded_obj);
            CURLERROR_RETVAL();
        }
        break;
    default:
        PyErr_SetString(PyExc_TypeError, "strings are not supported for this option");
        return NULL;
    }
    assert(str != NULL);
    /* Call setopt */
    res = curl_easy_setopt(self->handle, (CURLoption)option, str);
    /* Check for errors */
    if (res != CURLE_OK) {
        Py_XDECREF(encoded_obj);
        CURLERROR_RETVAL();
    }
    /* libcurl does not copy the value of CURLOPT_POSTFIELDS */
    if (option == CURLOPT_POSTFIELDS) {
        PyObject *store_obj;

        /* if obj was bytes, it was not encoded, and we need to incref obj.
         * if obj was unicode, it was encoded, and we need to incref
         * encoded_obj - except we can simply transfer ownership.
         */
        if (encoded_obj) {
            store_obj = encoded_obj;
        } else {
            /* no encoding is performed, incref the original object. */
            store_obj = obj;
            Py_INCREF(store_obj);
        }

        Py_XSETREF(self->postfields_obj, store_obj);
    } else {
        Py_XDECREF(encoded_obj);
    }
    Py_RETURN_NONE;
}


#define IS_LONG_OPTION(o)   (o < CURLOPTTYPE_OBJECTPOINT)
#ifdef CURLOPTTYPE_BLOB
#define IS_OFF_T_OPTION(o)  ((o) >= CURLOPTTYPE_OFF_T && (o) < CURLOPTTYPE_BLOB)
#define IS_BLOB_OPTION(o)   ((o) >= CURLOPTTYPE_BLOB)
#else
#define IS_OFF_T_OPTION(o)  ((o) >= CURLOPTTYPE_OFF_T)
#endif


static PyObject *
do_curl_setopt_int(CurlObject *self, int option, PyObject *obj)
{
    long d;
    PY_LONG_LONG ld;
    int res;

    if (IS_LONG_OPTION(option)) {
        d = PyLong_AsLong(obj);
        if (d == -1 && PyErr_Occurred()) {
            return NULL;
        }
        if (option == CURLOPT_POSTFIELDSIZE) {
            return do_curl_setopt_postfieldsize(self, (curl_off_t)d);
        }
        res = curl_easy_setopt(self->handle, (CURLoption)option, (long)d);
    } else if (IS_OFF_T_OPTION(option)) {
        ld = PyLong_AsLongLong(obj);
        if (ld == -1 && PyErr_Occurred()) {
            return NULL;
        }
        if (option == CURLOPT_POSTFIELDSIZE_LARGE) {
            return do_curl_setopt_postfieldsize(self, (curl_off_t)ld);
        }
        res = curl_easy_setopt(self->handle, (CURLoption)option, (curl_off_t)ld);
    } else {
        PyErr_SetString(PyExc_TypeError, "integers are not supported for this option");
        return NULL;
    }
    if (res != CURLE_OK) {
        CURLERROR_RETVAL();
    }
    Py_RETURN_NONE;
}


#undef IS_LONG_OPTION
#undef IS_OFF_T_OPTION




static PyObject *
do_curl_setopt_httppost(CurlObject *self, int option, int which, PyObject *obj)
{
    struct curl_httppost *post = NULL;
    struct curl_httppost *last = NULL;
    /* List of all references that have been INCed as a result of
     * this operation */
    PyObject *ref_params = NULL;
    /* Encoded values, alive until curl_formadd() has copied them */
    PyObject *encoded_objs = NULL;
    PyObject *nencoded_obj, *cencoded_obj, *oencoded_obj;
    int which_httppost_item, which_httppost_option;
    PyObject *httppost_option;
    Py_ssize_t i, len;
    int res;

    if (PyErr_WarnEx(PyExc_DeprecationWarning, "HTTPPOST is deprecated; use MIMEPOST", 1) != 0) {
        return NULL;
    }

    len = PyListOrTuple_Size(obj, which);
    if (len == 0)
        Py_RETURN_NONE;

    for (i = 0; i < len; i++) {
        char *nstr = NULL, *cstr = NULL;
        Py_ssize_t nlen = -1, clen = -1;
        PyObject *listitem = PyListOrTuple_GetItem(obj, i, which);

        which_httppost_item = PyListOrTuple_Check(listitem);
        if (!which_httppost_item) {
            PyErr_SetString(PyExc_TypeError, "list items must be list or tuple objects");
            goto error;
        }
        if (PyListOrTuple_Size(listitem, which_httppost_item) != 2) {
            PyErr_SetString(PyExc_TypeError, "list or tuple must contain two elements (name, value)");
            goto error;
        }
        if (PyText_AsStringAndSize(PyListOrTuple_GetItem(listitem, 0, which_httppost_item),
                &nstr, &nlen, &nencoded_obj) != 0) {
            PyErr_SetString(PyExc_TypeError, "list or tuple must contain a byte string or Unicode string with ASCII code points only as first element");
            goto error;
        }
        httppost_option = PyListOrTuple_GetItem(listitem, 1, which_httppost_item);
        if (PyText_Check(httppost_option)) {
            /* Handle strings as second argument for backwards compatibility */

            if (PyText_AsStringAndSize(httppost_option, &cstr, &clen, &cencoded_obj)) {
                Py_XDECREF(nencoded_obj);
                create_and_set_error_object(self, CURLE_BAD_FUNCTION_ARGUMENT);
                goto error;
            }
            /* INFO: curl_formadd() internally does memdup() the data, so
             * embedded NUL characters _are_ allowed here. */
            PYCURL_IGNORE_DEPRECATED_BEGIN
            res = curl_formadd(&post, &last,
                               CURLFORM_COPYNAME, nstr,
                               CURLFORM_NAMELENGTH, (long) nlen,
                               CURLFORM_COPYCONTENTS, cstr,
                               CURLFORM_CONTENTSLENGTH, (long) clen,
                               CURLFORM_END);
            PYCURL_IGNORE_DEPRECATED_END
            Py_XDECREF(cencoded_obj);
            if (res != CURLE_OK) {
                Py_XDECREF(nencoded_obj);
                CURLERROR_SET_RETVAL();
                goto error;
            }
        }
        /* assignment is intended */
        else if ((which_httppost_option = PyListOrTuple_Check(httppost_option))) {
            /* Supports content, file and content-type */
            Py_ssize_t tlen = PyListOrTuple_Size(httppost_option, which_httppost_option);
            int j, k;
            struct curl_forms *forms = NULL;

            /* Sanity check that there are at least two tuple items */
            if (tlen < 2) {
                Py_XDECREF(nencoded_obj);
                PyErr_SetString(PyExc_TypeError, "list or tuple must contain at least one option and one value");
                goto error;
            }

            if (tlen % 2 == 1) {
                Py_XDECREF(nencoded_obj);
                PyErr_SetString(PyExc_TypeError, "list or tuple must contain an even number of items");
                goto error;
            }

            /* Allocate enough space to accommodate length options for content or buffers, plus a terminator. */
            forms = PyMem_New(struct curl_forms, (tlen*2) + 1);
            if (forms == NULL) {
                Py_XDECREF(nencoded_obj);
                PyErr_NoMemory();
                goto error;
            }
            encoded_objs = PyList_New((Py_ssize_t)0);
            if (encoded_objs == NULL) {
                PyMem_Free(forms);
                Py_XDECREF(nencoded_obj);
                goto error;
            }

            /* Iterate all the tuple members pairwise */
            for (j = 0, k = 0; j < tlen; j += 2) {
                char *ostr;
                Py_ssize_t olen;
                int val, rv;

                if (j == (tlen-1)) {
                    PyErr_SetString(PyExc_TypeError, "expected value");
                    PyMem_Free(forms);
                    Py_XDECREF(nencoded_obj);
                    goto error;
                }
                if (!PyLong_Check(PyListOrTuple_GetItem(httppost_option, j, which_httppost_option))) {
                    PyErr_SetString(PyExc_TypeError, "option must be an integer");
                    PyMem_Free(forms);
                    Py_XDECREF(nencoded_obj);
                    goto error;
                }
                if (!PyText_Check(PyListOrTuple_GetItem(httppost_option, j+1, which_httppost_option))) {
                    PyErr_SetString(PyExc_TypeError, "value must be a byte string or a Unicode string with ASCII code points only");
                    PyMem_Free(forms);
                    Py_XDECREF(nencoded_obj);
                    goto error;
                }

                val = PyLong_AsLong(PyListOrTuple_GetItem(httppost_option, j, which_httppost_option));
                PYCURL_IGNORE_DEPRECATED_BEGIN
                if (val != CURLFORM_COPYCONTENTS &&
                    val != CURLFORM_FILE &&
                    val != CURLFORM_FILENAME &&
                    val != CURLFORM_CONTENTTYPE &&
                    val != CURLFORM_BUFFER &&
                    val != CURLFORM_BUFFERPTR)
                {
                    PyErr_SetString(PyExc_TypeError, "unsupported option");
                    PyMem_Free(forms);
                    Py_XDECREF(nencoded_obj);
                    goto error;
                }
                PYCURL_IGNORE_DEPRECATED_END

                if (PyText_AsStringAndSize(PyListOrTuple_GetItem(httppost_option, j+1, which_httppost_option), &ostr, &olen, &oencoded_obj)) {
                    /* exception should be already set */
                    PyMem_Free(forms);
                    Py_XDECREF(nencoded_obj);
                    goto error;
                }
                /* ostr points into oencoded_obj, which encoded_objs now owns */
                if (oencoded_obj != NULL) {
                    rv = PyList_Append(encoded_objs, oencoded_obj);
                    Py_DECREF(oencoded_obj);
                    if (rv != 0) {
                        PyMem_Free(forms);
                        Py_XDECREF(nencoded_obj);
                        goto error;
                    }
                }
                forms[k].option = val;
                forms[k].value = ostr;
                ++k;

                PYCURL_IGNORE_DEPRECATED_BEGIN
                if (val == CURLFORM_COPYCONTENTS) {
                    /* Contents can contain \0 bytes so we specify the length */
                    forms[k].option = CURLFORM_CONTENTSLENGTH;
                    forms[k].value = (const char *)olen;
                    ++k;
                } else if (val == CURLFORM_BUFFERPTR) {
                    PyObject *obj = NULL;

                    if (ref_params == NULL) {
                        ref_params = PyList_New((Py_ssize_t)0);
                        if (ref_params == NULL) {
                            PyMem_Free(forms);
                            Py_XDECREF(nencoded_obj);
                            goto error;
                        }
                    }

                    /* Keep a reference to the object that holds the ostr buffer. */
                    if (oencoded_obj == NULL) {
                        obj = PyListOrTuple_GetItem(httppost_option, j+1, which_httppost_option);
                    }
                    else {
                        obj = oencoded_obj;
                    }

                    /* Ensure that the buffer remains alive until curl_easy_cleanup() */
                    if (PyList_Append(ref_params, obj) != 0) {
                        PyMem_Free(forms);
                        Py_XDECREF(nencoded_obj);
                        goto error;
                    }

                    /* As with CURLFORM_COPYCONTENTS, specify the length. */
                    forms[k].option = CURLFORM_BUFFERLENGTH;
                    forms[k].value = (const char *)olen;
                    ++k;
                }
                PYCURL_IGNORE_DEPRECATED_END
            }
            PYCURL_IGNORE_DEPRECATED_BEGIN
            forms[k].option = CURLFORM_END;
            res = curl_formadd(&post, &last,
                               CURLFORM_COPYNAME, nstr,
                               CURLFORM_NAMELENGTH, (long) nlen,
                               CURLFORM_ARRAY, forms,
                               CURLFORM_END);
            PYCURL_IGNORE_DEPRECATED_END
            Py_CLEAR(encoded_objs);
            PyMem_Free(forms);
            if (res != CURLE_OK) {
                Py_XDECREF(nencoded_obj);
                CURLERROR_SET_RETVAL();
                goto error;
            }
        } else {
            /* Some other type was given, ignore */
            Py_XDECREF(nencoded_obj);
            PyErr_SetString(PyExc_TypeError, "unsupported second type in tuple");
            goto error;
        }
        Py_XDECREF(nencoded_obj);
    }
#ifdef HAVE_CURL_MIME
    if (self->mimepost_obj != NULL) {
        res = curl_easy_setopt(self->handle, CURLOPT_MIMEPOST, NULL);
        if (res != CURLE_OK) {
            CURLERROR_SET_RETVAL();
            goto error;
        }
    }
#endif

    PYCURL_IGNORE_DEPRECATED_BEGIN
    res = curl_easy_setopt(self->handle, CURLOPT_HTTPPOST, post);
    PYCURL_IGNORE_DEPRECATED_END
    /* Check for errors */
    if (res != CURLE_OK) {
        CURLERROR_SET_RETVAL();
        goto error;
    }
    /* Finally, decref previous httppost object and replace it with a
     * new one. */
#ifdef HAVE_CURL_MIME
    /*
     * CURLOPT_HTTPPOST and CURLOPT_MIMEPOST are mutually exclusive in libcurl.
     * Avoid resetting CURLOPT_MIMEPOST after CURLOPT_HTTPPOST succeeds because
     * that can clear the newly-set HTTPPOST payload on some libcurl versions.
     */
    util_curl_xdecref(self, PYCURL_MEMGROUP_MIMEPOST, NULL);
#endif
    if (util_curlhttppost_update(self, post, ref_params) != 0) {
        PYCURL_IGNORE_DEPRECATED_BEGIN
        (void)curl_easy_setopt(self->handle, CURLOPT_HTTPPOST, NULL);
        PYCURL_IGNORE_DEPRECATED_END
        goto error;
    }

    Py_RETURN_NONE;

error:
    PYCURL_IGNORE_DEPRECATED_BEGIN
    curl_formfree(post);
    PYCURL_IGNORE_DEPRECATED_END
    Py_XDECREF(encoded_objs);
    Py_XDECREF(ref_params);
    return NULL;
}


static PyObject *
do_curl_setopt_list(CurlObject *self, int option, int which, PyObject *obj)
{
    CurlSlistObject **old_slist_obj = NULL;
    struct curl_slist *slist = NULL;
    Py_ssize_t len;
    int res;

    switch (option) {
    case CURLOPT_HTTP200ALIASES:
        old_slist_obj = &self->http200aliases;
        break;
    case CURLOPT_HTTPHEADER:
        old_slist_obj = &self->httpheader;
        break;
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 37, 0)
    case CURLOPT_PROXYHEADER:
        old_slist_obj = &self->proxyheader;
        break;
#endif
    case CURLOPT_POSTQUOTE:
        old_slist_obj = &self->postquote;
        break;
    case CURLOPT_PREQUOTE:
        old_slist_obj = &self->prequote;
        break;
    case CURLOPT_QUOTE:
        old_slist_obj = &self->quote;
        break;
    case CURLOPT_TELNETOPTIONS:
        old_slist_obj = &self->telnetoptions;
        break;
#ifdef HAVE_CURLOPT_RESOLVE
    case CURLOPT_RESOLVE:
        old_slist_obj = &self->resolve;
        break;
#endif
#ifdef HAVE_CURL_7_20_0_OPTS
    case CURLOPT_MAIL_RCPT:
        old_slist_obj = &self->mail_rcpt;
        break;
#endif
#ifdef HAVE_CURLOPT_CONNECT_TO
    case CURLOPT_CONNECT_TO:
        old_slist_obj = &self->connect_to;
        break;
#endif
    default:
        /* None of the list options were recognized, raise exception */
        PyErr_SetString(PyExc_TypeError, "lists are not supported for this option");
        return NULL;
    }

    len = PyListOrTuple_Size(obj, which);
    if (len == 0)
        Py_RETURN_NONE;

    /* Just to be sure we do not bug off here */
    assert(old_slist_obj != NULL && slist == NULL);

    /* Handle regular list operations on the other options */
    slist = pycurl_list_or_tuple_to_slist(which, obj, len);
    if (slist == NULL) {
        return NULL;
    }
    res = curl_easy_setopt(self->handle, (CURLoption)option, slist);
    /* Check for errors */
    if (res != CURLE_OK) {
        curl_slist_free_all(slist);
        CURLERROR_RETVAL();
    }
    /* Finally, decref previous slist object and replace it with a
     * new one. */
    if (util_curlslist_update(old_slist_obj, slist) != 0) {
        (void)curl_easy_setopt(self->handle, (CURLoption)option, NULL);
        curl_slist_free_all(slist);
        return NULL;
    }

    Py_RETURN_NONE;
}


static PyObject *
do_curl_setopt_callable(CurlObject *self, int option, PyObject *obj, int use_memoryview_flag)
{
    /* We use function types here to make sure that our callback
     * definitions exactly match the <curl/curl.h> interface.
     */
    const curl_write_callback w_cb = write_callback;
    const curl_write_callback h_cb = header_callback;
    const curl_read_callback r_cb = read_callback;
    const curl_progress_callback pro_cb = progress_callback;
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 32, 0)
    const curl_xferinfo_callback xferinfo_cb = xferinfo_callback;
#endif
    const curl_debug_callback debug_cb = debug_callback;
    const curl_ioctl_callback ioctl_cb = ioctl_callback;
    const curl_opensocket_callback opensocket_cb = opensocket_callback;
#ifdef HAVE_CURLOPT_CLOSESOCKETFUNCTION
    const curl_closesocket_callback closesocket_cb = closesocket_callback;
#endif
    const curl_seek_callback seek_cb = seek_callback;
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 84, 0)
    const curl_sshhostkeycallback ssh_hostkey_cb = ssh_hostkey_callback;
    CURLcode res;
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 80, 0)
    const curl_prereq_callback prereq_cb = prereq_callback;
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 21, 0)
    const curl_fnmatch_callback fnmatch_cb = fnmatch_callback;
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 59, 0)
    const curl_resolver_start_callback resolver_start_cb = resolver_start_callback;
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 64, 0)
    const curl_trailer_callback trailer_cb = trailer_callback;
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 74, 0)
    const curl_hstsread_callback hstsread_cb = hstsread_callback;
    const curl_hstswrite_callback hstswrite_cb = hstswrite_callback;
#endif

    switch(option) {
    case CURLOPT_WRITEFUNCTION:
        Py_INCREF(obj);
        Py_CLEAR(self->writedata_fp);
        Py_CLEAR(self->w_cb);
        self->w_cb = obj;
        self->w_cb_memoryview = (use_memoryview_flag == 1) ? 1 : 0;
        curl_easy_setopt(self->handle, CURLOPT_WRITEFUNCTION, w_cb);
        curl_easy_setopt(self->handle, CURLOPT_WRITEDATA, self);
        break;
    case CURLOPT_HEADERFUNCTION:
        Py_INCREF(obj);
        Py_CLEAR(self->writeheader_fp);
        Py_CLEAR(self->h_cb);
        self->h_cb = obj;
        self->h_cb_memoryview = (use_memoryview_flag == 1) ? 1 : 0;
        curl_easy_setopt(self->handle, CURLOPT_HEADERFUNCTION, h_cb);
        curl_easy_setopt(self->handle, CURLOPT_WRITEHEADER, self);
        break;
    case CURLOPT_READFUNCTION:
        Py_INCREF(obj);
        Py_CLEAR(self->readdata_fp);
        Py_CLEAR(self->r_cb);
        self->r_cb = obj;
        curl_easy_setopt(self->handle, CURLOPT_READFUNCTION, r_cb);
        curl_easy_setopt(self->handle, CURLOPT_READDATA, self);
        break;
PYCURL_IGNORE_DEPRECATED_BEGIN
    case CURLOPT_PROGRESSFUNCTION:
        if (PyErr_WarnEx(PyExc_DeprecationWarning, "PROGRESSFUNCTION is deprecated; use XFERINFOFUNCTION", 1) != 0) {
            return NULL;
        }
        Py_INCREF(obj);
        Py_CLEAR(self->pro_cb);
        self->pro_cb = obj;
        curl_easy_setopt(self->handle, CURLOPT_PROGRESSFUNCTION, pro_cb);
        curl_easy_setopt(self->handle, CURLOPT_PROGRESSDATA, self);
        break;
PYCURL_IGNORE_DEPRECATED_END
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 32, 0)
    case CURLOPT_XFERINFOFUNCTION:
        Py_INCREF(obj);
        Py_CLEAR(self->xferinfo_cb);
        self->xferinfo_cb = obj;
        curl_easy_setopt(self->handle, CURLOPT_XFERINFOFUNCTION, xferinfo_cb);
        curl_easy_setopt(self->handle, CURLOPT_XFERINFODATA, self);
        break;
#endif
    case CURLOPT_DEBUGFUNCTION:
        Py_INCREF(obj);
        Py_CLEAR(self->debug_cb);
        self->debug_cb = obj;
        curl_easy_setopt(self->handle, CURLOPT_DEBUGFUNCTION, debug_cb);
        curl_easy_setopt(self->handle, CURLOPT_DEBUGDATA, self);
        break;
PYCURL_IGNORE_DEPRECATED_BEGIN
    case CURLOPT_IOCTLFUNCTION:
        if (PyErr_WarnEx(PyExc_DeprecationWarning, "IOCTLFUNCTION is deprecated; use SEEKFUNCTION", 1) != 0) {
            return NULL;
        }
        Py_INCREF(obj);
        Py_CLEAR(self->ioctl_cb);
        self->ioctl_cb = obj;
        curl_easy_setopt(self->handle, CURLOPT_IOCTLFUNCTION, ioctl_cb);
        curl_easy_setopt(self->handle, CURLOPT_IOCTLDATA, self);
        break;
PYCURL_IGNORE_DEPRECATED_END
    case CURLOPT_OPENSOCKETFUNCTION:
        Py_INCREF(obj);
        Py_CLEAR(self->opensocket_cb);
        self->opensocket_cb = obj;
        curl_easy_setopt(self->handle, CURLOPT_OPENSOCKETFUNCTION, opensocket_cb);
        curl_easy_setopt(self->handle, CURLOPT_OPENSOCKETDATA, self);
        break;
#ifdef HAVE_CURLOPT_CLOSESOCKETFUNCTION
    case CURLOPT_CLOSESOCKETFUNCTION:
        if (pycurl_curl_ensure_closesocket_owner(self) != 0) {
            return NULL;
        }
        pycurl_closesocket_owner_set_cb(self->closesocket_owner, obj);
        curl_easy_setopt(self->handle, CURLOPT_CLOSESOCKETFUNCTION, closesocket_cb);
        curl_easy_setopt(self->handle, CURLOPT_CLOSESOCKETDATA, self->closesocket_owner);
        break;
#endif
    case CURLOPT_SOCKOPTFUNCTION:
        Py_INCREF(obj);
        Py_CLEAR(self->sockopt_cb);
        self->sockopt_cb = obj;
        curl_easy_setopt(self->handle, CURLOPT_SOCKOPTFUNCTION, sockopt_cb);
        curl_easy_setopt(self->handle, CURLOPT_SOCKOPTDATA, self);
        break;
#ifdef HAVE_CURL_7_19_6_OPTS
    case CURLOPT_SSH_KEYFUNCTION:
        Py_INCREF(obj);
        Py_CLEAR(self->ssh_key_cb);
        self->ssh_key_cb = obj;
        curl_easy_setopt(self->handle, CURLOPT_SSH_KEYFUNCTION, ssh_key_cb);
        curl_easy_setopt(self->handle, CURLOPT_SSH_KEYDATA, self);
        break;
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 84, 0)
    case CURLOPT_SSH_HOSTKEYFUNCTION:
        /* Report libcurl refusing this option: silently not verifying
         * host keys is worse than failing here. */
        res = curl_easy_setopt(self->handle, CURLOPT_SSH_HOSTKEYFUNCTION, ssh_hostkey_cb);
        if (res != CURLE_OK) {
            CURLERROR_RETVAL();
        }
        Py_INCREF(obj);
        Py_CLEAR(self->ssh_hostkey_cb);
        self->ssh_hostkey_cb = obj;
        curl_easy_setopt(self->handle, CURLOPT_SSH_HOSTKEYDATA, self);
        break;
#endif
    case CURLOPT_SEEKFUNCTION:
        Py_INCREF(obj);
        Py_CLEAR(self->seek_cb);
        self->seek_cb = obj;
        curl_easy_setopt(self->handle, CURLOPT_SEEKFUNCTION, seek_cb);
        curl_easy_setopt(self->handle, CURLOPT_SEEKDATA, self);
        break;
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 80, 0)
    case CURLOPT_PREREQFUNCTION:
        Py_INCREF(obj);
        Py_CLEAR(self->prereq_cb);
        self->prereq_cb = obj;
        curl_easy_setopt(self->handle, CURLOPT_PREREQFUNCTION, prereq_cb);
        curl_easy_setopt(self->handle, CURLOPT_PREREQDATA, self);
        break;
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 21, 0)
    case CURLOPT_FNMATCH_FUNCTION:
        Py_INCREF(obj);
        Py_CLEAR(self->fnmatch_cb);
        self->fnmatch_cb = obj;
        curl_easy_setopt(self->handle, CURLOPT_FNMATCH_FUNCTION, fnmatch_cb);
        curl_easy_setopt(self->handle, CURLOPT_FNMATCH_DATA, self);
        break;
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 59, 0)
    case CURLOPT_RESOLVER_START_FUNCTION:
        Py_INCREF(obj);
        Py_CLEAR(self->resolver_start_cb);
        self->resolver_start_cb = obj;
        curl_easy_setopt(self->handle, CURLOPT_RESOLVER_START_FUNCTION, resolver_start_cb);
        curl_easy_setopt(self->handle, CURLOPT_RESOLVER_START_DATA, self);
        break;
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 64, 0)
    case CURLOPT_TRAILERFUNCTION:
        Py_INCREF(obj);
        Py_CLEAR(self->trailer_cb);
        self->trailer_cb = obj;
        curl_easy_setopt(self->handle, CURLOPT_TRAILERFUNCTION, trailer_cb);
        curl_easy_setopt(self->handle, CURLOPT_TRAILERDATA, self);
        break;
#endif
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 74, 0)
    case CURLOPT_HSTSREADFUNCTION:
        Py_INCREF(obj);
        Py_CLEAR(self->hstsread_cb);
        self->hstsread_cb = obj;
        curl_easy_setopt(self->handle, CURLOPT_HSTSREADFUNCTION, hstsread_cb);
        curl_easy_setopt(self->handle, CURLOPT_HSTSREADDATA, self);
        break;
    case CURLOPT_HSTSWRITEFUNCTION:
        Py_INCREF(obj);
        Py_CLEAR(self->hstswrite_cb);
        self->hstswrite_cb = obj;
        curl_easy_setopt(self->handle, CURLOPT_HSTSWRITEFUNCTION, hstswrite_cb);
        curl_easy_setopt(self->handle, CURLOPT_HSTSWRITEDATA, self);
        break;
#endif

    default:
        /* None of the function options were recognized, raise exception */
        PyErr_SetString(PyExc_TypeError, "functions are not supported for this option");
        return NULL;
    }
    Py_RETURN_NONE;
}


static PyObject *
do_curl_setopt_share(CurlObject *self, PyObject *obj)
{
    CurlShareObject *share;
    int res;

    if (self->share == NULL && (obj == NULL || obj == Py_None))
        Py_RETURN_NONE;

    if (self->share) {
        if (obj != Py_None) {
            PyErr_SetString(ErrorObject, "Curl object already sharing. Unshare first.");
            return NULL;
        }
        else {
            share = self->share;
            res = curl_easy_setopt(self->handle, CURLOPT_SHARE, NULL);
            if (res != CURLE_OK) {
                CURLERROR_RETVAL();
            }
            share_unregister_easy(share, self);
            self->share = NULL;
            Py_DECREF(share);
            Py_RETURN_NONE;
        }
    }
    if (!PyObject_TypeCheck(obj, p_CurlShare_Type)) {
        PyErr_SetString(PyExc_TypeError, "invalid arguments to setopt");
        return NULL;
    }
    share = (CurlShareObject*)obj;
    res = curl_easy_setopt(self->handle, CURLOPT_SHARE, share->share_handle);
    if (res != CURLE_OK) {
        CURLERROR_RETVAL();
    }
    self->share = share;
    Py_INCREF(share);

    if (share_register_easy(share, self) < 0) {
        curl_easy_setopt(self->handle, CURLOPT_SHARE, NULL);
        self->share = NULL;
        Py_DECREF(share);
        return NULL;
    }

    Py_RETURN_NONE;
}

#ifdef HAVE_CURL_MIME
static PyObject *
do_curl_setopt_mimepost(CurlObject *self, PyObject *obj)
{
    CurlMimeObject *mime;
    PyObject *old_mimepost_obj;
    int res;

    if (!PyObject_TypeCheck(obj, p_CurlMime_Type)) {
        PyErr_SetString(PyExc_TypeError, "setopt(option=MIMEPOST) expects a CurlMime object");
        return NULL;
    }

    mime = (CurlMimeObject *)obj;
    if (mime->mime == NULL) {
        PyErr_SetString(PyExc_ValueError, "setopt(option=MIMEPOST) received a closed mime object");
        return NULL;
    }
    if (!mime->owns_mime) {
        PyErr_SetString(PyExc_ValueError, "setopt(option=MIMEPOST) received a mime object already attached as subparts");
        return NULL;
    }
    if (mime->curl != self) {
        PyErr_SetString(PyExc_ValueError, "setopt(option=MIMEPOST) requires a CurlMime created with this Curl handle");
        return NULL;
    }

    /*
     * CURLOPT_HTTPPOST and CURLOPT_MIMEPOST are mutually exclusive in libcurl.
     * Unset the form first: libcurl has to stop pointing at it before
     * curl_formfree() runs, and unsetting it later would clear the new mime.
     */
    if (self->httppost != NULL) {
        PYCURL_IGNORE_DEPRECATED_BEGIN
        res = curl_easy_setopt(self->handle, CURLOPT_HTTPPOST, NULL);
        PYCURL_IGNORE_DEPRECATED_END
        if (res != CURLE_OK) {
            CURLERROR_RETVAL();
        }
    }

    res = curl_easy_setopt(self->handle, CURLOPT_MIMEPOST, mime->mime);
    if (res != CURLE_OK) {
        CURLERROR_RETVAL();
    }

    old_mimepost_obj = self->mimepost_obj;
    Py_INCREF(obj);
    self->mimepost_obj = obj;
    Py_XDECREF(old_mimepost_obj);

    util_curl_xdecref(self, PYCURL_MEMGROUP_HTTPPOST, NULL);

    Py_RETURN_NONE;
}
#endif


#ifdef HAVE_CURLOPT_CURLU
static PyObject *
do_curl_setopt_curlurl(CurlObject *self, PyObject *obj)
{
    CurlUrlObject *url;
    int res;

    if (!PyObject_TypeCheck(obj, p_CurlUrl_Type)) {
        PyErr_SetString(PyExc_TypeError, "setopt(option=CURLU) expects a CurlUrl object");
        return NULL;
    }

    url = (CurlUrlObject *)obj;
    if (url->url_handle == NULL) {
        PyErr_SetString(PyExc_ValueError, "setopt(option=CURLU) received a CurlUrl without a handle");
        return NULL;
    }

    res = curl_easy_setopt(self->handle, CURLOPT_CURLU, url->url_handle);
    if (res != CURLE_OK) {
        CURLERROR_RETVAL();
    }

    Py_XSETREF(self->curl_url, Py_NewRef(obj));
    Py_RETURN_NONE;
}
#endif


PYCURL_INTERNAL PyObject *
do_curl_setopt_filelike(CurlObject *self, int option, PyObject *obj)
{
    const char *method_name;
    PyObject *method;

    if (option == CURLOPT_READDATA) {
        method_name = "read";
    } else {
        method_name = "write";
    }
    method = PyObject_GetAttrString(obj, method_name);
    if (method) {
        PyObject *arglist;
        PyObject *rv;

        switch (option) {
            case CURLOPT_READDATA:
                option = CURLOPT_READFUNCTION;
                break;
            case CURLOPT_WRITEDATA:
                option = CURLOPT_WRITEFUNCTION;
                break;
            case CURLOPT_WRITEHEADER:
                option = CURLOPT_HEADERFUNCTION;
                break;
            default:
                PyErr_SetString(PyExc_TypeError, "objects are not supported for this option");
                Py_DECREF(method);
                return NULL;
        }

        arglist = Py_BuildValue("(iO)", option, method);
        /* reference is now in arglist */
        Py_DECREF(method);
        if (arglist == NULL) {
            return NULL;
        }
        rv = do_curl_setopt(self, arglist, NULL);
        Py_DECREF(arglist);
        return rv;
    } else {
        if (option == CURLOPT_READDATA) {
            PyErr_SetString(PyExc_TypeError, "object given without a read method");
        } else {
            PyErr_SetString(PyExc_TypeError, "object given without a write method");
        }
        return NULL;
    }
}


PYCURL_INTERNAL PyObject *
do_curl_setopt(CurlObject *self, PyObject *args, PyObject *kwargs)
{
    int option;
    PyObject *obj;
    int which;
    int use_memoryview_flag = -1;  /* sentinel: kwarg not supplied */
    static char *kwlist[] = {"option", "value", "use_memoryview", NULL};

    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "iO|$p:setopt",
                                     kwlist, &option, &obj, &use_memoryview_flag))
        return NULL;
    if (check_curl_state(self, PYCURL_REQUIRE_HANDLE | PYCURL_REQUIRE_NOT_RUNNING, "setopt") != 0)
        return NULL;

    /* early checks of option value */
    if (option <= 0)
        goto error;
#if LIBCURL_VERSION_NUM >= MAKE_LIBCURL_VERSION(7, 71, 0)
    if (option >= (int)CURLOPTTYPE_BLOB + OPTIONS_SIZE)
        goto error;
#else
    if (option >= (int)CURLOPTTYPE_OFF_T + OPTIONS_SIZE)
        goto error;
#endif
    if (option % 10000 >= OPTIONS_SIZE)
        goto error;

    if (use_memoryview_flag != -1 &&
        option != CURLOPT_WRITEFUNCTION &&
        option != CURLOPT_HEADERFUNCTION) {
        PyErr_SetString(PyExc_TypeError,
            "use_memoryview is only supported for WRITEFUNCTION and HEADERFUNCTION");
        return NULL;
    }

    /* Handle the case of None as the call of unsetopt() */
    if (obj == Py_None) {
        return util_curl_unsetopt(self, option);
    }

#ifdef CURLOPTTYPE_BLOB
    /* Blob options accept text and buffer objects alike */
    if (IS_BLOB_OPTION(option)) {
        return do_curl_setopt_blob(self, option, obj);
    }
#endif

    /* Handle the case of string arguments */
    if (PyText_Check(obj)) {
        return do_curl_setopt_string_impl(self, option, obj);
    }

    /* Handle the case of integer arguments */
    if (PyLong_Check(obj)) {
        return do_curl_setopt_int(self, option, obj);
    }

    /* Handle the case of list or tuple objects */
    which = PyListOrTuple_Check(obj);
    if (which) {
        PYCURL_IGNORE_DEPRECATED_BEGIN
        if (option == CURLOPT_HTTPPOST) {
            return do_curl_setopt_httppost(self, option, which, obj);
        } else {
            return do_curl_setopt_list(self, option, which, obj);
        }
        PYCURL_IGNORE_DEPRECATED_END
    }

    /* Handle the case of function objects for callbacks */
    if (PyFunction_Check(obj) || PyCFunction_Check(obj) ||
        PyCallable_Check(obj) || PyMethod_Check(obj)) {
        return do_curl_setopt_callable(self, option, obj, use_memoryview_flag);
    }
    /* handle the SHARE case */
    if (option == CURLOPT_SHARE) {
        return do_curl_setopt_share(self, obj);
    }

#ifdef HAVE_CURL_MIME
    if (option == CURLOPT_MIMEPOST) {
        return do_curl_setopt_mimepost(self, obj);
    }
#endif

#ifdef HAVE_CURLOPT_CURLU
    if (option == CURLOPT_CURLU) {
        return do_curl_setopt_curlurl(self, obj);
    }
#endif

    /*
    Handle the case of file-like objects.

    Given an object with a write method, we will call the write method
    from the appropriate callback.

    Files in Python 3 are not FILE * instances and therefore cannot
    be directly given to curl, so this method handles all I/O to
    Python objects.
    */
    if (option == CURLOPT_READDATA ||
        option == CURLOPT_WRITEDATA ||
        option == CURLOPT_WRITEHEADER)
    {
        return do_curl_setopt_filelike(self, option, obj);
    }

    /* Failed to match any of the function signatures -- return error */
error:
    PyErr_SetString(PyExc_TypeError, "invalid arguments to setopt");
    return NULL;
}


PYCURL_INTERNAL PyObject *
do_curl_setopt_string(CurlObject *self, PyObject *args)
{
    int option;
    PyObject *obj;

    if (!PyArg_ParseTuple(args, "iO:setopt", &option, &obj))
        return NULL;
    if (check_curl_state(self, PYCURL_REQUIRE_HANDLE | PYCURL_REQUIRE_NOT_RUNNING, "setopt") != 0)
        return NULL;

    /* Handle the case of string arguments */
    if (PyText_Check(obj)) {
        return do_curl_setopt_string_impl(self, option, obj);
    }

    /* Failed to match any of the function signatures -- return error */
    PyErr_SetString(PyExc_TypeError, "invalid arguments to setopt_string");
    return NULL;
}


#if defined(HAVE_CURL_OPENSSL)
/* load ca certs from string */
PYCURL_INTERNAL PyObject *
do_curl_set_ca_certs(CurlObject *self, PyObject *args)
{
    PyObject *cadata;
    PyObject *encoded_obj;
    char *buffer;
    Py_ssize_t length;
    int res;

    if (!PyArg_ParseTuple(args, "O:cadata", &cadata))
        return NULL;

    // This may result in cadata string being encoded twice,
    // not going to worry about it for now
    if (!PyText_Check(cadata)) {
        PyErr_SetString(PyExc_TypeError, "set_ca_certs argument must be a byte string or a Unicode string with ASCII code points only");
        return NULL;
    }

    res = PyText_AsStringAndSize(cadata, &buffer, &length, &encoded_obj);
    if (res) {
        PyErr_SetString(PyExc_TypeError, "set_ca_certs argument must be a byte string or a Unicode string with ASCII code points only");
        return NULL;
    }

    Py_CLEAR(self->ca_certs_obj);
    if (encoded_obj) {
        self->ca_certs_obj = encoded_obj;
    } else {
        Py_INCREF(cadata);
        self->ca_certs_obj = cadata;
    }

    res = curl_easy_setopt(self->handle, CURLOPT_SSL_CTX_FUNCTION, (curl_ssl_ctx_callback) ssl_ctx_callback);
    if (res != CURLE_OK) {
        Py_CLEAR(self->ca_certs_obj);
        CURLERROR_RETVAL();
    }

    res = curl_easy_setopt(self->handle, CURLOPT_SSL_CTX_DATA, self);
    if (res != CURLE_OK) {
        Py_CLEAR(self->ca_certs_obj);
        CURLERROR_RETVAL();
    }

    Py_RETURN_NONE;
}
#endif
