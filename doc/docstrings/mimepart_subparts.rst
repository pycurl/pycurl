subparts(child) -> None

Attach another ``CurlMime`` as the multipart content of this part.

Ownership of *child* transfers to this tree, so it is released with the
parent. Setting this part's content again, with ``data()``, ``filedata()``,
``data_cb()`` or another ``subparts()``, releases the previously attached
child and closes it.

Corresponds to `curl_mime_subparts`_ in libcurl.

:param CurlMime child: the tree to attach.

.. _curl_mime_subparts:
    https://curl.se/libcurl/c/curl_mime_subparts.html
