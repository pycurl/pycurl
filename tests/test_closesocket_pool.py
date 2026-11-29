import gc
import os
import socket
import ssl
import threading
import weakref
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import pytest

import pycurl

from . import util

pytestmark = pytest.mark.skipif(
    util.pycurl_version_less_than(7, 21, 7), reason="libcurl < 7.21.7"
)


class KeepAliveHandler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def do_GET(self):
        self.send_response(200)
        self.send_header("Content-Length", "0")
        self.end_headers()

    def log_message(self, fmt, *args):
        pass


@pytest.fixture
def keepalive_server():
    servers = []

    def start():
        server = ThreadingHTTPServer(("127.0.0.1", 0), KeepAliveHandler)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        servers.append(server)
        return f"http://127.0.0.1:{server.server_port}/"

    yield start
    for server in servers:
        server.shutdown()
        server.server_close()


@pytest.fixture
def keepalive_url(keepalive_server):
    return keepalive_server()


@pytest.fixture
def tls_url_without_close_notify():
    certs = os.path.join(os.path.dirname(__file__), "certs")
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(
        os.path.join(certs, "server.crt"), os.path.join(certs, "server.key")
    )
    stop = threading.Event()

    def serve():
        with ctx.wrap_socket(listener.accept()[0], server_side=True) as conn:
            for _ in range(2):
                conn.recv(65536)
                conn.sendall(b"HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n")
            stop.wait()

    with socket.create_server(("127.0.0.1", 0)) as listener:
        threading.Thread(target=serve, daemon=True).start()
        yield f"https://127.0.0.1:{listener.getsockname()[1]}/"
        stop.set()


def make_curl(url, closesocket, cls=pycurl.Curl):
    curl = cls()
    curl.setopt(pycurl.URL, url)
    curl.setopt(pycurl.WRITEFUNCTION, len)
    curl.setopt(pycurl.CLOSESOCKETFUNCTION, closesocket)
    return curl


def recorder(calls):
    def closesocket(curlfd):
        calls.append(curlfd)
        socket.close(curlfd)
        return 0

    return closesocket


def make_pool(kind, del_without_super=False):
    cls = pycurl.CurlMulti if kind == "multi" else pycurl.CurlShare
    if del_without_super:
        cls = type("Sub", (cls,), {"__del__": lambda self: None})
    pool = cls()
    if kind == "share":
        pool.setopt(pycurl.SH_SHARE, pycurl.LOCK_DATA_CONNECT)
    return pool


def drain(multi):
    num_handles = 1
    while num_handles:
        _, num_handles = multi.perform()
        multi.select(1.0)


def transfer(pool, curl):
    if isinstance(pool, pycurl.CurlMulti):
        pool.add_handle(curl)
        drain(pool)
        pool.remove_handle(curl)
    else:
        curl.setopt(pycurl.SHARE, pool)
        curl.perform()


@pytest.mark.parametrize("pool_kind", ["multi", "share"])
def test_pool_outlives_easy(keepalive_url, pool_kind):
    calls = []
    closesocket = recorder(calls)
    ref = weakref.ref(closesocket)

    with make_pool(pool_kind) as pool:
        with make_curl(keepalive_url, closesocket) as curl:
            transfer(pool, curl)

        del curl, closesocket
        gc.collect()

        assert calls == [], "the connection is still pooled, nothing closed it yet"
        assert ref() is not None, "the pool must keep the callback alive"

    assert len(calls) == 1

    del pool
    gc.collect()
    assert ref() is None


@pytest.mark.parametrize("pool_kind", ["multi", "share"])
def test_clearing_pool_referents_keeps_owners_alive(keepalive_url, pool_kind):
    calls = []
    with make_pool(pool_kind) as pool:
        with make_curl(keepalive_url, recorder(calls)) as curl:
            transfer(pool, curl)
        for referent in gc.get_referents(pool):
            if isinstance(referent, (set, list)):
                referent.clear()

    assert len(calls) == 1


@pytest.mark.parametrize("pool_kind", ["multi", "share"])
def test_pool_cycle_through_the_callback_is_collectable(keepalive_url, pool_kind):
    pool = make_pool(pool_kind)

    def closesocket(curlfd, _pool=pool):
        socket.close(curlfd)
        return 0

    ref = weakref.ref(closesocket)
    with make_curl(keepalive_url, closesocket) as curl:
        transfer(pool, curl)

    del pool, closesocket
    gc.collect()
    assert ref() is None


@pytest.mark.parametrize("pool_kind", ["multi", "share"])
def test_pool_dealloc_skips_the_callback(keepalive_url, pool_kind):
    calls = []
    pool = make_pool(pool_kind, del_without_super=True)
    with make_curl(keepalive_url, recorder(calls)) as curl:
        transfer(pool, curl)

    del pool
    assert calls == []


def test_multi_dealloc_skips_the_callback_of_a_running_transfer():
    calls = []
    with socket.create_server(("127.0.0.1", 0)) as listener:
        url = f"http://127.0.0.1:{listener.getsockname()[1]}/"
        with make_curl(url, recorder(calls)) as curl:
            multi = make_pool("multi", del_without_super=True)
            multi.add_handle(curl)
            multi.perform()
            del multi
            assert calls == []


@pytest.mark.parametrize("pool_kind", ["multi", "share"])
def test_failing_callback_does_not_silence_others(
    keepalive_server, unraisable, pool_kind
):
    calls = []

    def closesocket(curlfd):
        calls.append(curlfd)
        socket.close(curlfd)
        if len(calls) == 1:
            raise RuntimeError("first close fails")
        return 0

    with make_pool(pool_kind) as pool:
        for _ in range(2):
            with make_curl(keepalive_server(), closesocket) as curl:
                transfer(pool, curl)

    assert len(calls) == 2
    assert unraisable == [RuntimeError]


@util.only_ssl_backends("openssl")
@pytest.mark.parametrize(
    "driver", ["perform", "dealloc", "share_then_multi", "multi_then_share"]
)
def test_share_connection_closed_in_another_multi(tls_url_without_close_notify, driver):
    url = tls_url_without_close_notify
    calls = []
    share = make_pool("share")

    def attach(curl):
        curl.setopt(pycurl.SSL_VERIFYPEER, 0)
        curl.setopt(pycurl.SSL_VERIFYHOST, 0)
        curl.setopt(pycurl.SHARE, share)
        return curl

    with attach(make_curl(url, recorder(calls))) as opener:
        opener.perform()

    reuser = SubCurl() if driver == "dealloc" else pycurl.Curl()
    reuser.setopt(pycurl.URL, url)
    reuser.setopt(pycurl.WRITEFUNCTION, len)
    reuser.setopt(pycurl.FORBID_REUSE, 1)
    if driver in ("perform", "dealloc"):
        attach(reuser)
        reuser.perform()
        del share
        if driver == "dealloc":
            del reuser
            assert calls == [], "a dealloc closes its shutdown list without Python"
            return
        reuser.close()
    else:
        multi = make_pool("multi")
        if driver == "share_then_multi":
            attach(reuser)
        multi.add_handle(reuser)
        if driver == "multi_then_share":
            attach(reuser)
        drain(multi)
        multi.remove_handle(reuser)
        reuser.close()
        share.close()
        multi.close()

    assert len(calls) == 1


def test_share_without_connect_does_not_keep_the_callback(keepalive_url):
    closesocket = recorder([])
    ref = weakref.ref(closesocket)
    with pycurl.CurlShare() as share:
        share.setopt(pycurl.SH_SHARE, pycurl.LOCK_DATA_DNS)
        with make_curl(keepalive_url, closesocket) as curl:
            curl.setopt(pycurl.SHARE, share)
            curl.perform()

        del curl, closesocket
        gc.collect()
        assert ref() is None


def test_standalone_easy_closes_its_pooled_connection(keepalive_url):
    calls = []
    closesocket = recorder(calls)
    ref = weakref.ref(closesocket)

    with make_curl(keepalive_url, closesocket) as curl:
        curl.perform()
        del closesocket

    assert len(calls) == 1

    del curl
    gc.collect()
    assert ref() is None


def test_duphandle_owners_are_independent(keepalive_url):
    inherited, replaced = [], []

    with make_curl(keepalive_url, recorder(inherited)) as parent:
        with parent.duphandle() as dup:
            parent.setopt(pycurl.CLOSESOCKETFUNCTION, recorder(replaced))
            dup.perform()
        assert len(inherited) == 1, "the clone must close through its own owner"
        assert replaced == []
        parent.perform()

    assert len(replaced) == 1
    assert len(inherited) == 1


@pytest.mark.parametrize("withdraw", ["unsetopt", "reset"])
def test_withdrawing_the_callback_silences_pooled_connections(keepalive_url, withdraw):
    calls = []
    with pycurl.CurlShare() as share:
        share.setopt(pycurl.SH_SHARE, pycurl.LOCK_DATA_CONNECT)

        with make_curl(keepalive_url, recorder(calls)) as curl:
            curl.setopt(pycurl.SHARE, share)
            curl.perform()
            if withdraw == "unsetopt":
                curl.unsetopt(pycurl.CLOSESOCKETFUNCTION)
            else:
                curl.reset()

    assert calls == [], "the callback was withdrawn before the pool closed"


class SubCurl(pycurl.Curl):
    def __del__(self):
        # No super() call
        pass


def test_pooled_callback_runs_after_dealloc_teardown(keepalive_url):
    calls = []
    with pycurl.CurlShare() as share:
        share.setopt(pycurl.SH_SHARE, pycurl.LOCK_DATA_CONNECT)

        curl = make_curl(keepalive_url, recorder(calls), SubCurl)
        curl.setopt(pycurl.SHARE, share)
        curl.perform()

        del curl
        assert calls == [], "the connection is still pooled, nothing closed it yet"

    assert len(calls) == 1, "the easy's teardown phase must not outlive the easy"


def test_dealloc_phase_does_not_reach_other_pools(keepalive_url):
    calls = []
    multi = pycurl.CurlMulti()

    def close_multi(curlfd):
        multi.close()
        socket.close(curlfd)
        return 0

    share = make_pool("share")
    with make_curl(keepalive_url, close_multi) as curl:
        transfer(share, curl)
        curl.unsetopt(pycurl.SHARE)

    curl = make_curl(keepalive_url, recorder(calls), SubCurl)
    transfer(multi, curl)
    curl.setopt(pycurl.SHARE, share)
    del share

    del curl
    assert len(calls) == 1, "closing the multi from inside the Curl's dealloc"


def test_multi_dealloc_phase_does_not_reach_released_easies(keepalive_url):
    calls = []

    class Easy(pycurl.Curl):
        def __del__(self):
            with make_curl(keepalive_url, recorder(calls)) as curl:
                curl.perform()
            super().__del__()

    multi = make_pool("multi", del_without_super=True)
    multi.add_handle(make_curl(keepalive_url, recorder([]), Easy))
    del multi
    assert len(calls) == 1, "a transfer run from a __del__ the multi triggers"


def test_owner_cycle_is_collectable(keepalive_url):
    curl = pycurl.Curl()

    def closesocket(curlfd, _curl=curl):
        socket.close(curlfd)
        return 0

    ref = weakref.ref(closesocket)
    curl.setopt(pycurl.URL, keepalive_url)
    curl.setopt(pycurl.WRITEFUNCTION, len)
    curl.setopt(pycurl.CLOSESOCKETFUNCTION, closesocket)
    curl.perform()

    del curl, closesocket
    gc.collect()
    assert ref() is None
