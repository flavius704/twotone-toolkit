#!/usr/bin/env python3
"""A window in a program that has an event loop already: here that of asyncio.
docs/event-loops.md has the rules."""
import asyncio

import twotone as tt
from twotone import call


class Countdown:
    def __init__(self):
        self.finished = asyncio.Event()
        self.left = 60
        self.window = call("tt_window", "Countdown", tt.COLOURS_2)
        self.display = call("tt_display", self.window, str(self.left))
        self.again = call("tt_button", self.window, "Start again")
        call("tt_show", self.window)
        for descriptor in tt.descriptors():
            asyncio.get_running_loop().add_reader(descriptor, self.look)
        self.look()

    def look(self):
        """Has to run until there are no more events, each time before asyncio sleeps after a
        call of the toolkit: that also draws what changed."""
        while (event := tt.wait(0)) is not None:
            if event.type == tt.EVENT_CLOSE:
                self.finished.set()
            elif event.type == tt.EVENT_PRESS and event.item == self.again:
                self.show(60)

    def show(self, seconds):
        self.left = seconds
        call("tt_set_text", self.display, str(seconds))

    async def count(self):
        while True:
            await asyncio.sleep(1)
            if self.left > 0:
                self.show(self.left - 1)
                self.look()


async def main():
    countdown = Countdown()
    counting = asyncio.create_task(countdown.count())
    await countdown.finished.wait()
    counting.cancel()
    for descriptor in tt.descriptors():
        asyncio.get_running_loop().remove_reader(descriptor)


call("tt_init", tt.API_1)
try:
    call("tt_set_application", "twotone-example-countdown")
    asyncio.run(main())
finally:
    call("tt_quit")
