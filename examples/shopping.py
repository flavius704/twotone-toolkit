#!/usr/bin/env python3
"""The shopping list of shopping.c in Python."""
import twotone as tt
from twotone import call


class ShoppingList:
    def __init__(self):
        window = call("tt_window", "Shopping list", tt.COLOURS_2)
        menu = call("tt_menu", window, "File")
        self.quit = call("tt_menu_item", menu, "Quit")
        call("tt_set_key", self.quit, ord("q"), tt.CTRL)

        # The field takes the space that is left over, the button only what it needs.
        top = call("tt_grid", window, 2)
        self.field = call("tt_field", top, "")
        call("tt_set_hint", self.field, "What do you need?")
        call("tt_weight", self.field, 1, 0)
        self.add = call("tt_button", top, "Add")

        self.list = call("tt_list", window)
        call("tt_set_size", self.list, 360, 200)

        bottom = call("tt_grid", window, 2)
        self.counted = call("tt_label", bottom, "")
        call("tt_weight", self.counted, 1, 0)
        self.remove = call("tt_button", bottom, "Remove")
        call("tt_set_key", self.remove, tt.KEY_DELETE, 0)

        self.show_count()
        call("tt_set_focus", self.field)
        call("tt_show", window)

    def show_count(self):
        count = call("tt_count", self.list)
        call("tt_set_text", self.counted, f"{count} thing{'' if count == 1 else 's'}")
        call("tt_set_enabled", self.remove, tt.value_of(self.list) >= 0)

    def add_thing(self):
        text = tt.text_of(self.field)
        if text:
            call("tt_add", self.list, text)
            call("tt_set_text", self.field, "")
            call("tt_set_focus", self.field)
            self.show_count()

    def remove_thing(self):
        chosen = tt.value_of(self.list)
        if chosen >= 0:
            call("tt_remove", self.list, chosen)
        self.show_count()

    def run(self):
        while True:
            event = tt.wait()
            what = event.type, event.item
            if event.type == tt.EVENT_CLOSE or what == (tt.EVENT_PRESS, self.quit):
                return
            if what in ((tt.EVENT_PRESS, self.add), (tt.EVENT_ACTIVATE, self.field)):
                self.add_thing()
            elif what == (tt.EVENT_PRESS, self.remove):
                self.remove_thing()
            elif what == (tt.EVENT_CHANGE, self.list):
                self.show_count()


call("tt_init", tt.API_1)
try:
    call("tt_set_application", "twotone-example-shopping")
    ShoppingList().run()
finally:
    call("tt_quit")
