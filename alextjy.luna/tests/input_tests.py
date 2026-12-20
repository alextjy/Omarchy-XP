"""Exercise switching without touching the running compositor or input method."""
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from input_context import resolve
from input_sources import Session, catalogue, keyboard_group


class Seat:
    def __init__(self):
        self.current = "xkb:us"
        self.sources = {"xkb:us": ("US", "US"), "fcitx:pinyin": ("Pinyin", "拼")}
        self.calls = []

    def read(self):
        self.ready = bool(self.current)
        return self.sources, self.current

    def switch(self, target, address):
        self.calls.append(address)
        if not self.current:
            return False
        self.current = next(key for key, value in self.sources.items() if value == target)
        return True


class InputTests(unittest.TestCase):
    def test_group_and_variant(self):
        keys = [
            dict(name="main", layout="us,de", variant="intl,", active_layout_index=1),
            dict(name="second", layout="us,de", variant="intl,", active_layout_index=0),
            dict(name="alternate", layout="us,de", variant="", active_layout_index=0),
            dict(name="virtual", layout="us,de", variant="intl,", active_layout_index=None)
        ]
        keyboard, names = keyboard_group(keys, "main")
        self.assertEqual(names, ["main", "second"])
        entries = [("keyboard-us", "US", "", "", "en", "en"), ("pinyin", "Pinyin", "", "", "拼", "zh_CN")]
        sources, current = catalogue(keyboard, entries, "keyboard-us")
        self.assertEqual(list(sources), ["xkb:us:intl", "xkb:de", "fcitx:pinyin"])
        self.assertEqual(current, "xkb:de")
        self.assertEqual(catalogue(keyboard, [], "")[1], "xkb:de")
        self.assertEqual(catalogue({}, entries, "keyboard-us")[1], "xkb:us")
        self.assertEqual(catalogue(keyboard, entries, "pinyin")[1], "fcitx:pinyin")

    def test_rule_priority(self):
        rules = [dict(kind="app", match="firefox"), dict(kind="title", match="editor"),
                 dict(kind="site", match="example.com"), dict(kind="site", match="example.com/docs")]
        window = dict(app="firefox", title="Editor")
        for url, expected in [("https://evil-example.com/docs", 1), ("https://example.com/docs2", 2),
                              ("https://m.example.com/docs/a?q=1", 3), ("", 1)]:
            with patch("input_context.browser_url", return_value=url):
                self.assertEqual(resolve(window, rules)[0], rules[expected])
        self.assertEqual(resolve(dict(app="chrome-example.com__docs-Default"), rules)[0], rules[3])
        terminal = [dict(kind="app", match="foot"), dict(kind="program", match="nvim")]
        with patch("input_context.foreground_program", return_value="nvim"):
            self.assertEqual(resolve(dict(app="foot"), terminal)[0], terminal[1])

    def test_user_switch_survives_title_change(self):
        seat = Seat()
        session = Session(seat)
        session.configure(dict(rules=[dict(kind="app", match="foot", source="fcitx:pinyin")]))
        session.window = dict(app="foot", address="1")
        self.assertEqual(session.update()["current"], "fcitx:pinyin")
        self.assertEqual(session.update("next")["current"], "xkb:us")
        session.window["title"] = "A new tab"
        self.assertEqual(session.update()["current"], "xkb:us")
        self.assertEqual(session.update("last")["current"], "fcitx:pinyin")
        self.assertEqual(session.update("previous")["current"], "xkb:us")
        session.window["address"] = "2"
        self.assertEqual(session.update()["current"], "fcitx:pinyin")

    def test_remember_and_unplug(self):
        seat = Seat()
        session = Session(seat)
        session.configure(dict(fallback="remember"))
        session.window = dict(app="editor")
        session.update()
        session.window = dict(app="chat")
        session.update("next")
        session.window = dict(app="editor")
        self.assertEqual(session.update()["current"], "xkb:us")
        session.window = dict(app="chat")
        self.assertEqual(session.update()["current"], "fcitx:pinyin")
        seat.current = "xkb:us"
        del seat.sources["fcitx:pinyin"]
        self.assertEqual(session.update("fcitx:pinyin")["warning"], "inputUnavailable")

    def test_delayed_input_context_and_focus_change(self):
        seat = Seat()
        seat.current = ""
        session = Session(seat)
        session.configure(dict(rules=[dict(kind="app", match="editor", source="fcitx:pinyin")]))
        session.window = dict(app="editor", address="1")
        session.update()
        self.assertEqual(session.pending, "fcitx:pinyin")
        seat.current = "xkb:us"
        session.window = dict(app="chat", address="2")
        self.assertEqual(session.update()["current"], "xkb:us")
        self.assertEqual(seat.calls, ["1"])

    def test_input_field_can_appear_after_focus_settles(self):
        seat = Seat()
        seat.current = ""
        session = Session(seat)
        session.configure(dict(fallback="fcitx:pinyin", onFocus=True))
        session.window = dict(app="chat", address="1")
        for _ in range(4):
            self.assertFalse(session.update()["show"])
        seat.current = "xkb:us"
        status = session.update()
        self.assertTrue(status["show"])
        self.assertEqual(status["current"], "fcitx:pinyin")
        self.assertEqual(session.update("last")["current"], "xkb:us")

    def test_first_field_replaces_stale_method_only_once(self):
        seat = Seat()
        session = Session(seat)
        session.configure(dict(fallback="fcitx:pinyin"))
        session.window = dict(app="chat", address="1")
        session.update()
        seat.current = "xkb:us"
        self.assertEqual(session.update(field=True)["current"], "fcitx:pinyin")
        seat.current = "xkb:us"
        self.assertEqual(session.update(field=True)["current"], "xkb:us")
        session.window = dict(app="chat", address="2")
        session.update()
        session.update("next")
        self.assertEqual(session.update(field=True)["current"], "xkb:us")

    def test_preview_does_not_apply_a_pending_rule(self):
        seat = Seat()
        seat.current = ""
        session = Session(seat)
        session.configure(dict(fallback="fcitx:pinyin"))
        session.window = dict(app="chat", address="1")
        session.update()
        seat.current = "xkb:us"
        status = session.update("show")
        self.assertTrue(status["show"])
        self.assertEqual(status["current"], "xkb:us")
        self.assertEqual(session.pending, "fcitx:pinyin")
        self.assertEqual(session.update()["current"], "fcitx:pinyin")


if __name__ == "__main__":
    unittest.main()
