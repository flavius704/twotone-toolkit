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
        threading.Thread(target=self.run, daemon=True).start()

    def add(self, thing, number, *arguments):
        """An event of an object such as wl_keyboard#12, with whole numbers as
        arguments. It reaches the program before anything Sway sends later."""
        data = struct.pack(f"={len(arguments)}I", *arguments)
        with self.lock:
            self.extra += struct.pack("=II", int(thing.split("#")[1]),
                                      (HEAD + len(data)) << 16 | number) + data

    def run(self):
        program, _ = self.listener.accept()
        server = socket.socket(socket.AF_UNIX)
        server.connect(os.path.join(os.environ["XDG_RUNTIME_DIR"], os.environ["WAYLAND_DISPLAY"]))
        rest = b"" # of the server's last message, which has not arrived yet
        waiting = [] # descriptors that came with it
        while True:
            readable, _, _ = select.select([program, server], [], [], 0.01)
            for source in readable:
                data, files, _, _ = socket.recv_fds(source, 65536, 28)
                if not data:
                    program.close()
                    server.close()
                    return
                if source is program:
                    self.send(server, data, files)
                else:
                    data = rest + data
                    end = 0
                    while len(data) - end >= HEAD:
                        size = struct.unpack_from("=I", data, end + 4)[0] >> 16
                        if len(data) - end < size:
                            break
                        end += size
                    rest = data[end:]
                    waiting += files
                    if end > 0: # descriptors cannot travel without a byte
                        self.send(program, data[:end], waiting)
                        waiting = []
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
