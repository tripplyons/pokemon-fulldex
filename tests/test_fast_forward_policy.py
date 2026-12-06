from pathlib import Path
import unittest
ROOT=Path(__file__).resolve().parents[1]
class FastPolicyIntegrationTests(unittest.TestCase):
    def test_explicit_hold_has_no_implicit_direction_brake(self):
        s=(ROOT/'frontend/main.cpp').read_text()
        self.assertIn('FastForwardTapBrake(cfg.smartFast, dirs != 0, freeWalk, fastLock, now - dirSince, speed)',s)
        self.assertNotIn('if (speed > 1 && dirs && !freeWalk && !fastLock && now - dirSince < 250)',s)
    def test_function_watch_games_use_their_own_field(self):
        s=(ROOT/'frontend/main.cpp').read_text()
        self.assertIn('if (!funcWatchOn) lastFieldForSpeed = fieldNow && !appBottom;',s)
        self.assertIn('lastFieldForSpeed = FastForwardWatchedField(',s)
        self.assertIn('funcWatch.Ran(pt.on ? pt.field : bw2.field, 16), picked.name',s)
    def test_analog_rt_lt_and_keyboard_use_the_shared_hold_state(self):
        s=(ROOT/'frontend/main.cpp').read_text()
        self.assertIn('const bool padFastDown = fastTrigger.Update(ps.rt);',s)
        self.assertIn('const bool fastDown = kbFast || padFastDown;',s)
        self.assertIn('in == Controls::IN_RT ? p.rt : in == Controls::IN_LT ? p.lt',s)
if __name__=='__main__':unittest.main()
