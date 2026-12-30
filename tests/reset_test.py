from io import BytesIO

import pytest

import pycurl

from . import util


def test_reset_preserves_default_useragent(app, curl):
    curl.setopt(pycurl.USERAGENT, "Phony/42")
    curl.setopt(pycurl.URL, f"{app}/header?h=user-agent")
    sio = BytesIO()
    curl.setopt(pycurl.WRITEFUNCTION, sio.write)
    curl.perform()
    assert sio.getvalue().decode() == "Phony/42"

    curl.reset()
    curl.setopt(pycurl.URL, f"{app}/header?h=user-agent")
    sio = BytesIO()
    curl.setopt(pycurl.WRITEFUNCTION, sio.write)
    curl.perform()
    assert sio.getvalue().decode().startswith("PycURL")


@util.min_libcurl(7, 58, 0)
def test_reset_with_mimepost_restores_get(app, curl):
    with pycurl.CurlMime(curl) as mime:
        mime.add_field("field", "value")
        curl.setopt(pycurl.MIMEPOST, mime)
        curl.reset()

        curl.setopt(pycurl.URL, f"{app}/success")
        sio = BytesIO()
        curl.setopt(pycurl.WRITEFUNCTION, sio.write)
        curl.perform()
        assert sio.getvalue() == b"success"


@util.min_libcurl(7, 21, 3)
def test_reset_drops_unused_resolve(app, curl):
    curl.setopt(pycurl.RESOLVE, [f"{app.removeprefix('http://')}:127.0.0.2"])
    with curl.duphandle():
        curl.reset()

        curl.setopt(pycurl.URL, f"{app}/success")
        sio = BytesIO()
        curl.setopt(pycurl.WRITEFUNCTION, sio.write)
        curl.perform()
        assert sio.getvalue() == b"success"


def test_reset_after_close_raises():
    c = pycurl.Curl()
    c.close()
    with pytest.raises(pycurl.error):
        c.reset()
