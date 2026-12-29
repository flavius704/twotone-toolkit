"""Stands between a program and Sway and passes everything on. A test can add
events that Sway would not send, but other servers do."""
import os
import select
import socket
import struct
import threading

HEAD = 8 # bytes of a message before its arguments: object, then size and number


class Between:
    """For one program. It has to connect to the socket at `path`."""

    def __init__(self, path):
        self.path = path
        self.listener = socket.socket(socket.AF_UNIX)
        self.listener.bind(path)
        self.listener.listen(1)
        self.extra = b""
        self.lock = threading.Lock()
        self.last = None
        self.holding = False
        self.thread = threading.Thread(target=self.run, daemon=True)
        self.thread.start()

    def add(self, thing, number, *arguments):
        """An event of an object such as wl_keyboard#12, with whole numbers as
        arguments. It reaches the program before anything Sway sends later."""
        data = struct.pack(f"={len(arguments)}I", *arguments)
        with self.lock:
            self.extra += struct.pack("=II", int(thing.split("#")[1]),
                                      (HEAD + len(data)) << 16 | number) + data

    def hold_after(self, thing, number):
        """Once the program has got this event, what Sway sends waits. Events from
        add() still pass."""
        self.last = int(thing.split("#")[1]), number

    def release(self):
        self.last = None
        self.holding = False

    def whole_messages(self, data):
        """How many bytes at the beginning may go to the program now."""
        end = 0
        while len(data) - end >= HEAD and not self.holding:
            thing, rest = struct.unpack_from("=II", data, end)
            if len(data) - end < rest >> 16:
                break
            end += rest >> 16
            if (thing, rest & 0xFFFF) == self.last:
                self.holding = True
        return end

    def run(self):
        program, _ = self.listener.accept()
        server = socket.socket(socket.AF_UNIX)
        server.connect(os.path.join(os.environ["XDG_RUNTIME_DIR"], os.environ["WAYLAND_DISPLAY"]))
        rest = b"" # from the server, not passed on yet
        waiting = [] # descriptors that came with it
        while True:
            readable, _, _ = select.select([program, server], [], [], 0.01)
            for source in readable:
                try:
                    data, files, _, _ = socket.recv_fds(source, 65536, 28)
                except ConnectionResetError: # it ended with something of ours unread
                    data, files = b"", []
                if not data:
                    program.close()
                    server.close()
                    return
                if source is program:
                    self.send(server, data, files)
                else:
                    rest += data
                    waiting += files
            end = self.whole_messages(rest)
            if end > 0: # descriptors cannot travel without a byte
                self.send(program, rest[:end], waiting)
                rest, waiting = rest[end:], []
            with self.lock:
                extra, self.extra = self.extra, b""
            self.send(program, extra, [])

    @staticmethod
    def send(target, data, files):
        try:
            if data or files:
                sent = socket.send_fds(target, [data], files)
                target.sendall(data[sent:])
        except OSError:
            pass # it has gone; the next read notices
        for file in files:
            os.close(file)
