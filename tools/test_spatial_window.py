"""Headless checks of the Visites UI adapter, job ownership and interrupted builds."""
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import MagicMock, patch
import sys
import threading
import world50_spatial as s
import world50_spatial_window as ui
from test_world50_spatial import fixture

def check_window(cache):
    import tkinter as tk
    from tkinter import ttk
    with patch.object(tk,'Tk'),patch.object(tk,'Button'),patch.object(tk,'Label'), \
         patch.object(tk,'StringVar'),patch.object(ttk,'Progressbar'):
        screen=ui.SpatialWindow(cache,None)
        screen.window.protocol.assert_called_with('WM_DELETE_WINDOW',screen.window.iconify)
        screen.window.bind.assert_called_once()
        screen.pause_bake()
        assert screen.pause_file.is_file()
        # A restart with a deliberate pause must wait for the user.
        screen=ui.SpatialWindow(cache,None)
        task=threading.Thread(target=screen.checkpoint,daemon=True)
        task.start()
        assert screen.waiting.wait(2)
        screen.pause_bake()
        task.join(2)
        assert not task.is_alive() and not screen.pause_file.exists()
        msg=dict(stage='COPY',done=100,total=1000,position=100,limit=1000,original=1000,spatial=0,free=100)
        screen.update_progress(msg,1)
        screen.update_progress(dict(msg,done=300,position=300),3)
        assert screen.remaining==7 and screen.bar.configure.call_args.kwargs['value']==30
        screen.update_progress(dict(msg,stage='RESUME',spatial=50),4)
        screen.update_progress(dict(msg,stage='PACK',spatial=50),5)
        assert screen.remaining is None
        screen.update_progress(dict(msg,stage='PACK',position=550,spatial=100),10)
        assert screen.remaining==5
        screen.q.put(dict(finished=True))
        screen.poll()
        screen.window.destroy.assert_called_once()
        assert screen.code==0

def test(root,library):
    cache=root/'lean'
    cache.mkdir()
    stage=root/'earth'
    source=root/'source.gpu'
    data=fixture(89,12)+fixture(-89,34)
    data+=s.END.pack(b'W50READY',2,len(data))
    source.write_bytes(data)
    check_window(cache)
    assert s.schedule(cache,stage,library,source)
    ticket=cache/'spatial.pending'
    assert ticket.is_file()
    with s.owner(cache) as acquired:
        assert acquired
        assert not s.schedule(cache,stage,library,source)
        with patch.object(ui,'SpatialWindow') as window:
            assert s.worker(cache)==0
            window.assert_not_called()
    events=[]
    def run(screen):
        def post(message):
            events.append(message['stage'])
            if message['stage']==interrupt and message['done']:
                raise InterruptedError('simulated process interruption')
        screen.job(lambda:None,post)
        return 0
    def fake_screen(cache,job):
        screen=MagicMock()
        screen.job=job
        screen.run.side_effect=lambda:run(screen)
        return screen
    with patch.object(ui,'SpatialWindow',fake_screen):
        for interrupt in ('COPY','PACK'):
            try:s.worker(cache)
            except InterruptedError:pass
            else:raise AssertionError('interruption was not reached')
            assert ticket.exists()
        interrupt=None
        assert s.worker(cache)==0
    assert not ticket.exists()
    assert (cache/'world50.gpu').read_bytes()==data==source.read_bytes()
    s.verify(cache/'world50-spatial.gpu',s.SPATIAL)
    assert (cache/'spatial.status').read_text().startswith('READY ')
    assert all(key in events for key in ('COPY','RESUME','PACK','CHECK'))
    assert not s.schedule(cache,stage,library,source)
    print('Visites window, pause, ETA, single owner, copy/pack recovery and no duplicate OK')

if __name__=='__main__':
    with TemporaryDirectory() as folder:test(Path(folder),Path(sys.argv[1]))
