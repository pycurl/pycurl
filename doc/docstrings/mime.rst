CurlMime(curl=None) -> New CurlMime object

Creates a new :ref:`CurlMime <mime>` tree, corresponding to a ``curl_mime``
handle in libcurl. Pass it to ``Curl.setopt(pycurl.MIMEPOST, mime)`` to send
it as the request body.

The ``CurlMime`` object can be used as a context manager. Exiting the
context calls ``close()``.

Corresponds to `curl_mime_init`_ in libcurl.

:param Curl curl: the :ref:`Curl object <curlobject>` to create the tree with.
    Optional since libcurl 7.87.0.

.. _curl_mime_init:
    https://curl.se/libcurl/c/curl_mime_init.html
