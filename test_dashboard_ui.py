"""Headless interaction and actual Pillow rendering, without starting Windows games."""
import tempfile
import unittest
from pathlib import Path
from unittest.mock import Mock, patch
from PIL import Image
import dashboard as ui
import launcher
import workshops as ws


class Screens(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.folder = Path(tmp.name)
        patcher = patch.object(ui,'LOCAL',self.folder/'images')
        patcher.start()
        self.addCleanup(patcher.stop)
        a = self.a = launcher.Launcher.__new__(launcher.Launcher)
        a.busy, a.failures, a.sync_note, a.quest_version = {}, {}, '', 'v1'
        a.root, a.invoke = Mock(), Mock()
        a.active = None
        a.scanning = a.closing = a.sound = False
        a.weekly = True
        a.prefs = self.folder / 'prefs.json'
        a.plays = {'team/planete': 5, 'team/faune':3,'team/moteur':2}
        a.parked, a.enabled, a.this_week = set(),set(),set()
        a.week = launcher.week_id()
        a.material = a.profile = a.lag = 0
        a.titles = launcher.DEFAULTS
        a.states = {key: ws.State(self.folder,'b'*40,1,'Jouer',head='a'*40,next_commit='b'*40)
                    for key in [*a.plays,ws.MAIN,ws.FLAT,'team/extra']}
        for i in range(9):
            a.states['team/install'+str(i)] = ws.State(self.folder,'a'*40,None,'Installer')
        self.u = a.ui = ui.Dashboard.__new__(ui.Dashboard)
        self.u.team, self.u.app = launcher.team,a
        self.u.reset()
        self.paint()

    def paint(self):
        self.u.pending = False
        self.frame = self.u.render(960,540)

    def press(self, *buttons):
        for button in buttons:
            self.u.pad(1,button)
            self.paint()
            self.assertIn(self.u.focus,self.u.boxes)

    def test_order_and_teams(self):
        self.assertEqual(self.u.entries(),[*self.a.plays,'team/extra'])
        self.assertTrue(self.a.reserved('main'))
        self.assertTrue(self.a.reserved('team/install0'))
        self.a.this_week.add('team/extra')
        self.assertIn('team/extra',self.u.entries())
        self.a.toggle('team/install0')
        self.assertIn('team/install0',self.u.entries())
        self.a.toggle('team/install0')
        self.assertNotIn('team/install0',self.u.entries())

    def test_pad(self):
        self.assertEqual(self.u.focus,'team/planete')
        self.press(8,4096)
        self.a.invoke.assert_called_with('pull:team/planete',1)
        self.press(2,8,1,4096)
        self.a.invoke.assert_called_with('team/faune',1)
        self.press(512,4096)
        self.a.invoke.assert_called_with('rubin',1)
        self.press(512,2,8,8,1,1,0x4000,0x8000,4096)
        self.assertEqual((self.a.material,self.a.profile),(1,1))
        self.a.invoke.assert_called_with('solo',1)
        self.press(512)
        self.assertEqual(self.u.current,'team/faune')

    def test_system_scrolling(self):
        self.press(16,8,*([2]*10))
        self.assertEqual(self.u.focus,'mandate:team/install8')
        self.press(4096)
        self.assertFalse(self.a.reserved('team/install8'))
        self.press(1,2,8,4096)
        self.assertTrue(self.a.sound)
        self.a.sound = False
        self.press(8192)
        self.assertIsNone(self.u.panel)

    def test_drop_and_delete_original(self):
        source = self.folder/'test.png'
        photo = Image.new('RGB',(320,320),'red')
        photo.paste('blue',(0,70,320,250))
        photo.save(source)
        ui.import_png(source,'team/planete','fond')
        source.unlink()
        with Image.open(ui.destination('team/planete','fond')) as stored:
            self.assertEqual(stored.size,(320,180))
            self.assertEqual(stored.getpixel((0,0))[:3],(0,0,255))
        self.assertFalse(ui.destination('team/planete','vignette').exists())
        source.write_bytes(b'not an image')
        with self.assertRaises(OSError):
            ui.import_png(source,'team/planete','fond')
        with Image.open(ui.destination('team/planete','fond')) as stored:
            stored.verify()

    def test_empty_and_flash(self):
        normal = self.frame.getpixel((50,262))
        self.press(4096)
        self.assertNotEqual(normal,self.frame.getpixel((50,262)))
        self.a.states.clear()
        self.paint()
        self.press(4096)
        self.assertEqual(self.u.panel,'teams')

    def test_all_panels_at_minimum_and_widescreen(self):
        for w,h in [(900,540),(1600,900)]:
            for tab in range(3):
                self.u.tab = tab
                for panel in (None,'teams','interface','images'):
                    self.u.panel = panel
                    self.u.render(w,h)
                    for row in self.u.rows:
                        for key in row:
                            x,y,right,bottom = self.u.boxes[key]
                            self.assertTrue(0 <= x < right <= w and 0 <= y < bottom <= h, key)

    def test_mouse_drag_zone_and_selection(self):
        self.u.canvas = Mock()
        self.u.canvas.winfo_rootx.return_value = 100
        self.u.canvas.winfo_rooty.return_value = 50
        self.assertEqual(self.u.drop_zone(Mock(x_root=720,y_root=220)),('team/planete','fond'))
        x,y,right,bottom = self.u.boxes['tile:team/faune']
        event = Mock(x=x+10,y=y+10,x_root=x+110,y_root=y+60)
        self.assertEqual(self.u.drop_zone(event),('team/faune','vignette'))
        self.u.press(event)
        self.u.release(event)
        self.paint()
        self.assertEqual(self.u.current,'team/faune')
        self.assertEqual(self.u.focus,'team/faune')

    def test_boot_and_bindings(self):
        import sys
        with patch.dict(sys.modules,{'tkinterdnd2':Mock()}), patch.object(ui.tk,'Canvas') as canvas, \
                patch.object(launcher,'Pads'), patch.object(launcher.Launcher,'refresh'):
            root = Mock()
            root.winfo_screenwidth.return_value = 1920
            root.winfo_screenheight.return_value = 1080
            root.focus_displayof.return_value = canvas.return_value
            with patch.object(ws,'ROOT',self.folder):
                launcher.Pads.return_value.poll.return_value = []
                app = launcher.Launcher(root)
                self.assertTrue(canvas.return_value.drop_target_register.called)
                self.assertEqual(canvas.return_value.dnd_bind.call_count,4)
                self.assertEqual(app.ui.render(1280,720).size,(1280,720))

    def test_continuous_ribbon(self):
        with patch.object(ui.time,'monotonic',return_value=10) as clock:
            self.press(2,8)
            self.assertEqual(self.u.current,'team/faune')
            self.assertEqual(self.u.rows[-1],['tile:team/faune','tile:team/moteur','tile:team/extra'])
            start = self.u.boxes['tile:team/faune'][0]
            clock.return_value += ui.STEP_SECONDS / 2
            self.u.advance_ribbon([0,8])
            self.paint()
            self.assertLess(self.u.boxes['tile:team/faune'][0],start)
            self.assertEqual(self.u.current,'team/faune')
            for name in ('moteur','extra','planete'):
                clock.return_value += 3*ui.STEP_SECONDS
                self.u.advance_ribbon([0,8])
                self.paint()
                self.assertEqual(self.u.current,'team/'+name)
            self.u.advance_ribbon([0,0])
            self.assertIsNone(self.u.hold)
            self.press(4)
            self.assertEqual(self.u.current,'team/extra')
            self.u.advance_ribbon([0,None])
            self.assertIsNone(self.u.hold)
            self.press(1,8)
            self.assertEqual(self.u.focus,'pull:team/extra')
            self.assertIsNone(self.u.hold)

    def test_hold_mouse_arrow(self):
        self.u.canvas = Mock()
        with patch.object(ui.time,'monotonic',return_value=1) as clock:
            box = self.u.boxes['rail-right']
            event = Mock(x=box[0]+8,y=box[1]+8)
            self.u.motion(event)
            self.u.press(event)
            self.paint()
            self.assertEqual(self.u.current,'team/faune')
            clock.return_value += 1
            self.u.advance_ribbon([])
            self.paint()
            self.assertEqual(self.u.current,'team/moteur')
            self.u.release(event)
            self.assertIsNone(self.u.hold)
            self.paint()
            self.assertEqual(self.u.current,'team/moteur')

    def test_hidden_and_three_card_wrap(self):
        self.a.parked.add('team/extra')
        self.paint()
        self.press(2,4)
        self.assertEqual(self.u.current,'team/moteur')
        self.assertEqual(self.u.rows[-1],['tile:team/moteur','tile:team/planete','tile:team/faune'])
        self.a.parked.update(['team/moteur','team/faune'])
        self.paint()
        self.assertNotIn('rail-right',self.u.boxes)

    def test_three_revisions(self):
        from dataclasses import replace
        key = 'team/planete'
        for entry,owner,tab in [(key,key,0),('solo',ws.FLAT,2),('split',ws.FLAT,2)]:
            self.u.tab = tab
            self.u.selected[tab] = entry
            self.a.states[owner] = replace(self.a.states[owner],built='c'*40,behind=1,next_commit='b'*40)
            self.u.focus = None
            self.paint()
            self.assertEqual(self.u.rows[1],[entry,'compile:'+entry,'pull:'+entry])
            self.press(4096)
            self.a.invoke.assert_called_with(entry,1)
            self.press(8,4096)
            self.a.invoke.assert_called_with('compile:'+entry,1)
            self.press(8,4096)
            self.a.invoke.assert_called_with('pull:'+entry,1)
            self.a.states[owner] = replace(self.a.states[owner],behind=0,next_commit='')
            self.paint()
            self.assertEqual(self.u.rows[1],[entry,'compile:'+entry])

    def test_real_action_dispatch(self):
        from dataclasses import replace
        key = 'team/planete'
        state = replace(self.a.states[key],built='c'*40)
        for prefix,playing in [('',True),('compile:',False),('pull:',None)]:
            self.a.states[key] = state
            self.a.active = None
            self.a.busy.clear()
            self.a.status = Mock()
            self.a.submit = lambda job,done: job()
            with patch.object(ws,'execute') as execute, patch.object(ws,'advance') as advance, patch.object(ws,'inspect'):
                launcher.Launcher.invoke(self.a,prefix+key)
                if playing is None:
                    advance.assert_called_once_with(key,state)
                    execute.assert_not_called()
                else:
                    self.assertEqual(execute.call_args.args[:3],(key,state,playing))
                    advance.assert_not_called()
