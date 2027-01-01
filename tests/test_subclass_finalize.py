import datetime
import gc
import socket
import sys
import threading
import time
import types
import weakref

import pytest

import pycurl

from . import util


def raise_value_error(*args):
    raise ValueError("boom")


def raising_closesocketfunction(fds):
    def closesocketfunction(curlfd):
        fds.append(curlfd)
        raise ValueError("boom")

    return closesocketfunction


def recording_closesocketfunction(calls):
    def closesocketfunction(curlfd):
        calls.append(curlfd)
        socket.socket(fileno=curlfd).close()
        return 0

    return closesocketfunction


def preload_hsts(curl, hstswrite):
    expire = datetime.datetime.now(datetime.timezone.utc) + datetime.timedelta(days=1)
    entries = [(b"example.com", expire, True)]
    curl.setopt(pycurl.HSTS_CTRL, pycurl.CURLHSTS_ENABLE)
    curl.setopt(pycurl.HSTSREADFUNCTION, lambda: entries.pop() if entries else None)
    curl.setopt(pycurl.HSTSWRITEFUNCTION, hstswrite)


def connect(curl, listener):
    curl.setopt(pycurl.URL, f"http://127.0.0.1:{listener.port}/")
    curl.setopt(pycurl.CONNECT_ONLY, True)
    curl.perform()
    return listener.accept()


def base():
    return pycurl.Curl()


def plain_subclass():
    class MyCurl(pycurl.Curl):
        pass

    return MyCurl()


def del_override():
    class MyCurl(pycurl.Curl):
        def __del__(self):
            pass

    return MyCurl()


def del_override_in_cycle():
    curl = del_override()
    curl.myself = curl
    return curl


@pytest.mark.parametrize(
    "make_curl", [base, plain_subclass, del_override, del_override_in_cycle]
)
def test_handle_closes_its_socket(listener, make_curl):
    curl = make_curl()
    conn = connect(curl, listener)

    del curl
    gc.collect()
    assert listener.peer_closed(conn)


def test_del_storing_self_keeps_handle_open(listener):
    saved = []

    class MyCurl(pycurl.Curl):
        def __del__(self):
            saved.append(self)

    curl = MyCurl()
    conn = connect(curl, listener)

    del curl
    gc.collect()
    assert not listener.peer_closed(conn)
    assert len(saved) == 1
    assert saved[0].closed is False
    assert saved[0].getinfo(pycurl.ACTIVESOCKET) != -1
    saved[0].close()


def multi_base():
    return pycurl.CurlMulti()


def multi_plain_subclass():
    class MyMulti(pycurl.CurlMulti):
        pass

    return MyMulti()


def multi_del_override():
    class MyMulti(pycurl.CurlMulti):
        def __del__(self):
            pass

    return MyMulti()


def multi_del_with_super():
    class MyMulti(pycurl.CurlMulti):
        def __del__(self):
            super().__del__()

    return MyMulti()


def multi_del_override_in_cycle():
    multi = multi_del_override()
    multi.myself = multi
    return multi


@pytest.mark.parametrize(
    "make_multi",
    [
        multi_base,
        multi_plain_subclass,
        multi_del_override,
        multi_del_with_super,
        multi_del_override_in_cycle,
    ],
)
def test_multi_releases_its_easy(make_multi):
    multi = make_multi()
    curl = pycurl.Curl()
    multi.add_handle(curl)
    ref = weakref.ref(curl)

    del curl
    gc.collect()
    assert ref() is not None, "the multi should keep the easy alive"

    del multi
    gc.collect()
    assert ref() is None


def _multi_with_timer(make_multi, calls, tearing_down):
    def timerfunction(timeout_ms):
        if tearing_down:
            calls.append(timeout_ms)
        return 0

    multi = make_multi()
    multi.setopt(pycurl.M_TIMERFUNCTION, timerfunction)
    multi.add_handle(pycurl.Curl())
    return multi


def test_multi_del_with_super_invokes_callback():
    calls = []
    tearing_down = []
    multi = _multi_with_timer(multi_del_with_super, calls, tearing_down)

    tearing_down.append(True)
    del multi
    gc.collect()
    assert calls


def test_multi_del_without_super_skips_callback():
    calls = []
    tearing_down = []
    multi = _multi_with_timer(multi_del_override, calls, tearing_down)

    tearing_down.append(True)
    del multi
    gc.collect()
    assert calls == []


def test_multi_explicit_del_is_idempotent(unraisable):
    multi = pycurl.CurlMulti()
    multi.add_handle(pycurl.Curl())

    multi.__del__()
    assert multi.closed
    multi.__del__()

    del multi
    gc.collect()
    assert unraisable == []


def test_multi_explicit_del_while_running_is_refused(unraisable):
    multi = pycurl.CurlMulti()

    def timerfunction(timeout_ms):
        multi.__del__()
        return 0

    multi.setopt(pycurl.M_TIMERFUNCTION, timerfunction)
    multi.add_handle(pycurl.Curl())

    assert set(unraisable) == {pycurl.error}
    assert not multi.closed
    assert multi.close() is None


def test_multi_del_storing_self_keeps_it_usable():
    saved = []

    class MyMulti(pycurl.CurlMulti):
        def __del__(self):
            super().__del__()
            saved.append(self)

    multi = MyMulti()
    multi.add_handle(pycurl.Curl())

    del multi
    gc.collect()
    assert len(saved) == 1
    survivor = saved[0]
    assert survivor.closed
    with pytest.raises(pycurl.error):
        survivor.add_handle(pycurl.Curl())
    assert pycurl.Curl() not in survivor
    assert survivor.close() is None


def test_closesocketfunction_raising_during_dealloc(listener, unraisable):
    fds = []
    curl = pycurl.Curl()
    curl.setopt(pycurl.CLOSESOCKETFUNCTION, raising_closesocketfunction(fds))
    connect(curl, listener)

    del curl
    gc.collect()
    assert unraisable == [ValueError]
    # Fails if pycurl closed it behind the callback.
    socket.socket(fileno=fds[0]).close()


def test_closesocketfunction_raising_during_close(listener, unraisable):
    fds = []
    curl = pycurl.Curl()
    curl.setopt(pycurl.CLOSESOCKETFUNCTION, raising_closesocketfunction(fds))
    connect(curl, listener)

    assert curl.close() is None
    assert curl.closed
    assert unraisable == [ValueError]
    socket.socket(fileno=fds[0]).close()


def test_pending_exception_does_not_skip_closesocketfunction(listener):
    calls = []
    conns = []
    closesocketfunction = recording_closesocketfunction(calls)

    def connected():
        curl = pycurl.Curl()
        curl.setopt(pycurl.CLOSESOCKETFUNCTION, closesocketfunction)
        conns.append(connect(curl, listener))
        return curl

    # The handle dies while the TypeError from sorted() is still propagating.
    with pytest.raises(TypeError):
        sorted([connected(), "a"])
    gc.collect()

    assert calls, "the callback must run even with an exception pending"
    assert listener.peer_closed(conns[0])


@pytest.mark.parametrize("exc_type", [ValueError, KeyboardInterrupt])
@pytest.mark.parametrize("teardown", ["dealloc", "close"])
def test_multi_timer_error_during_teardown(unraisable, exc_type, teardown):
    tearing_down = []

    def timerfunction(timeout_ms):
        if tearing_down:
            raise exc_type("timer boom")
        return 0

    multi = pycurl.CurlMulti()
    multi.setopt(pycurl.M_TIMERFUNCTION, timerfunction)
    curl = pycurl.Curl()
    multi.add_handle(curl)

    del curl
    tearing_down.append(True)
    if teardown == "close":
        try:
            closed = multi.close()
        except exc_type as exc:
            pytest.fail(f"close() must not propagate {exc!r}")
        assert closed is None
    else:
        del multi
    gc.collect()
    assert set(unraisable) == {exc_type}


@util.min_libcurl(7, 32, 0)
def test_progress_error_during_multi_teardown(listener, unraisable):
    calls = []
    tearing_down = []

    def xferinfofunction(*args):
        if tearing_down:
            raise ValueError("progress boom")
        calls.append(args)
        return 0

    multi = pycurl.CurlMulti()
    curl = pycurl.Curl()
    curl.setopt(pycurl.URL, f"http://127.0.0.1:{listener.port}/")
    curl.setopt(pycurl.NOPROGRESS, False)
    curl.setopt(pycurl.XFERINFOFUNCTION, xferinfofunction)
    multi.add_handle(curl)
    deadline = time.monotonic() + 10.0
    running = True
    while running and not calls and time.monotonic() < deadline:
        _, running = multi.perform()
        multi.select(0.1)
    assert calls, "the transfer never reported progress"

    tearing_down.append(True)
    del curl, multi
    gc.collect()
    assert set(unraisable) == {ValueError}


@util.min_libcurl(7, 74, 0)
def test_hstswrite_raising_during_dealloc(listener, unraisable):
    curl = pycurl.Curl()
    preload_hsts(curl, raise_value_error)
    conn = connect(curl, listener)

    del curl
    gc.collect()
    assert unraisable == [ValueError]
    assert listener.peer_closed(conn)


@util.min_libcurl(7, 74, 0)
def test_del_without_super_skips_hstswrite(listener):
    written = []

    class MyCurl(pycurl.Curl):
        def __del__(self):
            pass

    curl = MyCurl()
    preload_hsts(curl, lambda entry, index: written.append(entry))
    conn = connect(curl, listener)

    del curl
    gc.collect()
    assert written == []
    assert listener.peer_closed(conn)


def test_del_without_super_skips_callback_but_closes_socket(listener):
    calls = []

    class MyCurl(pycurl.Curl):
        def __del__(self):
            pass

    curl = MyCurl()
    curl.setopt(pycurl.CLOSESOCKETFUNCTION, lambda curlfd: calls.append(curlfd))
    conn = connect(curl, listener)

    del curl
    gc.collect()
    assert calls == []
    assert listener.peer_closed(conn)


@pytest.mark.timeout(30, method="thread")
def test_del_without_super_detaches_from_share():
    with pycurl.CurlShare() as share:
        curl = del_override()
        curl.setopt(pycurl.SHARE, share)
        del curl


def test_del_with_super_invokes_callback(listener):
    calls = []

    class MyCurl(pycurl.Curl):
        def __del__(self):
            super().__del__()

    curl = MyCurl()
    curl.setopt(pycurl.CLOSESOCKETFUNCTION, recording_closesocketfunction(calls))
    conn = connect(curl, listener)

    del curl
    gc.collect()
    assert calls
    assert listener.peer_closed(conn)


def test_explicit_del_is_idempotent(listener, unraisable):
    curl = pycurl.Curl()
    conn = connect(curl, listener)

    curl.__del__()
    assert curl.closed
    assert listener.peer_closed(conn)
    curl.__del__()

    del curl
    gc.collect()
    assert unraisable == []


def test_explicit_del_while_running_is_refused(listener, unraisable):
    curl = pycurl.Curl()

    def sockoptfunction(curlfd, purpose):
        curl.__del__()
        return 0

    curl.setopt(pycurl.SOCKOPTFUNCTION, sockoptfunction)
    conn = connect(curl, listener)

    assert unraisable == [pycurl.error]
    assert not curl.closed
    curl.close()
    assert listener.peer_closed(conn)


def test_nested_del_keeps_the_teardown_window_open(listener, unraisable):
    curl = pycurl.Curl()

    def closesocketfunction(curlfd):
        curl.__del__()
        socket.socket(fileno=curlfd).close()
        raise ValueError("boom")

    curl.setopt(pycurl.CLOSESOCKETFUNCTION, closesocketfunction)
    connect(curl, listener)

    assert curl.close() is None
    assert unraisable == [pycurl.error, ValueError]


@pytest.mark.skipif(
    sys.version_info[:2] == (3, 13),
    reason="3.13 defers to the trashcan by a C recursion counter, not by stack use",
)
def test_long_chain_of_handles_does_not_exhaust_the_stack():
    freed = []

    def build_and_drop():
        head = pycurl.Curl()
        curl = head
        for _ in range(10000):
            following = pycurl.Curl()
            curl.setopt(
                pycurl.WRITEFUNCTION, types.MethodType(lambda *args: None, following)
            )
            curl = following
        tail = weakref.ref(curl)

        del curl, following, head
        freed.append(tail() is None)

    previous = threading.stack_size(512 * 1024)
    try:
        thread = threading.Thread(target=build_and_drop)
        thread.start()
        thread.join()
    finally:
        threading.stack_size(previous)
    assert freed == [True]


def test_dealloc_preserves_a_propagating_exception(listener, unraisable):
    fds = []
    closesocketfunction = raising_closesocketfunction(fds)

    def connected():
        curl = pycurl.Curl()
        curl.setopt(pycurl.CLOSESOCKETFUNCTION, closesocketfunction)
        connect(curl, listener)
        return curl

    with pytest.raises(TypeError):
        sorted([connected(), "a"])
    gc.collect()

    assert unraisable == [ValueError]
    socket.socket(fileno=fds[0]).close()


requires_mime = pytest.mark.skipif(
    not hasattr(pycurl, "CurlMime"), reason="libcurl without MIME support"
)


def mime_base(curl):
    return pycurl.CurlMime(curl)


def mime_plain_subclass(curl):
    class MyMime(pycurl.CurlMime):
        pass

    return MyMime(curl)


def mime_del_with_super(curl):
    class MyMime(pycurl.CurlMime):
        def __del__(self):
            super().__del__()

    return MyMime(curl)


def mime_del_override(curl):
    class MyMime(pycurl.CurlMime):
        def __del__(self):
            pass

    return MyMime(curl)


def _mime_with_free_hook(make_mime, curl, calls, nested=False):
    mime = make_mime(curl)
    target = mime.add_multipart(name="outer") if nested else mime
    part = target.addpart()
    part.name("field")
    part.data_cb(0, lambda userdata, size: b"", free=calls.append, userdata="ud")
    return mime


@requires_mime
@pytest.mark.parametrize(
    "make_mime", [mime_base, mime_plain_subclass, mime_del_with_super]
)
@pytest.mark.parametrize("nested", [False, True], ids=["flat", "subparts"])
def test_mime_teardown_invokes_free_callback(curl, make_mime, nested):
    calls = []
    mime = _mime_with_free_hook(make_mime, curl, calls, nested=nested)

    del mime
    gc.collect()
    assert calls == ["ud"]


@requires_mime
@pytest.mark.parametrize("nested", [False, True], ids=["flat", "subparts"])
def test_mime_del_without_super_skips_free_callback(curl, nested):
    calls = []
    mime = _mime_with_free_hook(mime_del_override, curl, calls, nested=nested)
    mime_ref = weakref.ref(mime)

    del mime
    gc.collect()
    assert calls == []
    assert mime_ref() is None


@requires_mime
@pytest.mark.parametrize(
    "make_mime", [mime_base, mime_del_with_super, mime_del_override]
)
def test_mime_teardown_invalidates_children(curl, make_mime):
    mime = make_mime(curl)
    child = mime.add_multipart(name="outer")

    del mime
    gc.collect()
    assert child.closed
    with pytest.raises(pycurl.error, match="no mime handle"):
        child.addpart()


@requires_mime
def test_clearing_mime_referents_still_closes_children(curl):
    mime = mime_del_override(curl)
    child = mime.add_multipart()
    for referent in gc.get_referents(mime):
        if isinstance(referent, list):
            referent.clear()

    del mime
    gc.collect()
    assert child.closed


@requires_mime
def test_mime_cycle_through_a_child_is_collectable(curl):
    mime = pycurl.CurlMime(curl)
    child = mime_plain_subclass(curl)
    child.cycle = mime
    mime.addpart().subparts(child)
    mime_ref = weakref.ref(mime)

    del mime, child
    gc.collect()
    assert mime_ref() is None


@requires_mime
def test_mime_explicit_del_is_idempotent(curl, unraisable):
    mime = pycurl.CurlMime(curl)

    mime.__del__()
    assert mime.closed
    mime.__del__()
    assert mime.closed
    assert unraisable == []


@requires_mime
def test_mime_explicit_del_while_running_is_refused(listener, unraisable):
    curl = pycurl.Curl()
    mime = pycurl.CurlMime(curl)
    mime.add_field("field", "value")
    curl.setopt(pycurl.MIMEPOST, mime)

    def sockoptfunction(curlfd, purpose):
        mime.__del__()
        return 0

    curl.setopt(pycurl.SOCKOPTFUNCTION, sockoptfunction)
    connect(curl, listener)

    assert unraisable == [pycurl.error]
    assert not mime.closed
    mime.close()
    curl.close()


@requires_mime
def test_mime_collected_during_perform_runs_free_callback(listener, unraisable):
    curl = pycurl.Curl()
    calls = []
    mime = pycurl.CurlMime(curl)
    part = mime.addpart()
    part.name("field")
    part.data_cb(0, lambda userdata, size: b"", free=calls.append, userdata="ud")
    del mime, part
    seen = []

    def sockoptfunction(curlfd, purpose):
        seen.append(list(calls))
        gc.collect()
        seen.append(list(calls))
        return 0

    curl.setopt(pycurl.SOCKOPTFUNCTION, sockoptfunction)
    connect(curl, listener)

    assert unraisable == []
    assert seen == [[], ["ud"]]
    curl.close()


@requires_mime
def test_closed_child_is_still_released_by_its_parent(curl):
    calls = []
    parent = pycurl.CurlMime(curl)
    child = parent.add_multipart(name="outer")
    part = child.addpart()
    part.name("field")
    part.data_cb(0, lambda userdata, size: b"", free=calls.append, userdata="ud")

    child.close()
    assert child.closed
    assert calls == []

    del parent, child, part
    gc.collect()
    assert calls == ["ud"]


@requires_mime
def test_mime_del_storing_self_keeps_it_closed(curl):
    saved = []

    class MyMime(pycurl.CurlMime):
        def __del__(self):
            super().__del__()
            saved.append(self)

    mime = MyMime(curl)
    del mime
    gc.collect()

    survivor = saved[0]
    assert survivor.closed
    with pytest.raises(pycurl.error, match="no mime handle"):
        survivor.addpart()


@requires_mime
@pytest.mark.parametrize("teardown", ["dealloc", "close"])
def test_mime_free_callback_error_reaches_unraisable(curl, unraisable, teardown):
    mime = pycurl.CurlMime(curl)
    part = mime.addpart()
    part.name("field")
    part.data_cb(0, lambda userdata, size: b"", free=raise_value_error)

    if teardown == "close":
        mime.close()
        assert mime.closed
    else:
        del mime, part
        gc.collect()

    assert unraisable == [ValueError]


def share_base():
    return pycurl.CurlShare()


def share_plain_subclass():
    class MyShare(pycurl.CurlShare):
        pass

    return MyShare()


def share_del_with_super():
    class MyShare(pycurl.CurlShare):
        def __del__(self):
            super().__del__()

    return MyShare()


def share_del_override():
    class MyShare(pycurl.CurlShare):
        def __del__(self):
            pass

    return MyShare()


@pytest.mark.parametrize(
    "make_share",
    [share_base, share_plain_subclass, share_del_with_super, share_del_override],
)
def test_share_teardown_detaches_its_easy(make_share):
    share = make_share()
    ref = weakref.ref(share)

    with pycurl.Curl() as curl:
        curl.setopt(pycurl.SHARE, share)
        del share
        gc.collect()
        assert ref() is not None, "the easy should keep the share alive"

    gc.collect()
    assert ref() is None


def build_share_easy_cycle(make_share):
    share = make_share()
    share.setopt(pycurl.SH_SHARE, pycurl.LOCK_DATA_DNS)
    curl = pycurl.Curl()
    curl.setopt(pycurl.SHARE, share)
    curl.setopt(pycurl.WRITEFUNCTION, lambda data, _c=curl: len(data))
    return weakref.ref(share), weakref.ref(curl)


@pytest.mark.parametrize("detach_on_close", [True, False])
def test_share_collected_in_a_cycle_with_its_easy(unraisable, detach_on_close):
    refs = build_share_easy_cycle(
        lambda: pycurl.CurlShare(detach_on_close=detach_on_close)
    )

    gc.collect()
    assert [ref() for ref in refs] == [None, None]
    assert unraisable == []


def test_share_resurrected_in_a_cycle_retries_its_close():
    saved = []

    class MyShare(pycurl.CurlShare):
        def __del__(self):
            super().__del__()
            saved.append(self)

    build_share_easy_cycle(MyShare)
    gc.collect()

    survivor = saved[0]
    assert not survivor.closed, "libcurl refuses to free a share an easy is attached to"
    assert survivor.close() is None
    assert survivor.closed


def test_share_explicit_del_is_idempotent(unraisable):
    share = pycurl.CurlShare()
    share.setopt(pycurl.SH_SHARE, pycurl.LOCK_DATA_DNS)

    share.__del__()
    assert share.closed
    share.__del__()
    assert share.closed
    assert unraisable == []


@pytest.mark.parametrize("detach_on_close", [True, False])
def test_share_explicit_del_with_attached_easy_leaves_it_open(
    unraisable, detach_on_close
):
    share = pycurl.CurlShare(detach_on_close=detach_on_close)

    with pycurl.Curl() as curl:
        curl.setopt(pycurl.SHARE, share)
        share.__del__()
        assert not share.closed
        assert unraisable == []

    assert share.close() is None


def test_share_del_storing_self_keeps_it_closed():
    saved = []

    class MyShare(pycurl.CurlShare):
        def __del__(self):
            super().__del__()
            saved.append(self)

    share = MyShare()
    del share
    gc.collect()

    survivor = saved[0]
    assert survivor.closed
    assert survivor.close() is None
