"""What passed between Sway and our program, from the log of WAYLAND_DEBUG."""
import re

EVENT = re.compile(r"^\[ *[\d.]+\] (?:\{[^}]*\} )?( -> )?(\w+)[#@](\d+)\.(\w+)\((.*)\)")
KEY_Q = "16"


def messages(path, since):
    """(sent by us, kind, number, name, [arguments]) after that many bytes."""
    with open(path, errors="replace") as file:
        file.seek(since)
        for line in file:
            found = EVENT.match(line)
            if found:
                sent, kind, number, name, rest = found.groups()
                yield bool(sent), kind, number, name, rest.split(", ")


def key_q_arrived(path, since):
    return any(kind == "wl_keyboard" and name == "key" and values[2:] == [KEY_Q, "1"]
               for _, kind, _, name, values in messages(path, since))


def quit_clicks_arrived(path, since, x, y):
    """The first click has to arrive on File, at x, y in the window. If it does,
    a menu has to open. The second one has to arrive in that menu. Returns
    whether all that the program needed for quitting has reached it."""
    surface = place = first = None
    opened = False
    for sent, kind, _, name, values in messages(path, since):
        if kind == "wl_pointer" and name == "enter":
            surface, place = values[1], (float(values[2]), float(values[3]))
        elif kind == "wl_pointer" and name == "leave":
            surface = None
        elif kind == "wl_pointer" and name == "motion":
            place = float(values[1]), float(values[2])
        elif kind == "xdg_popup" and name == "popup_done":
            return False  # Sway closed the menu
        elif sent and name == "get_popup":
            opened = True
        elif kind == "wl_pointer" and name == "button" and values[3] == "1" and surface:
            if first is None:
                if abs(place[0] - x) < 3 and abs(place[1] - y) < 3:
                    first = surface
            elif surface != first:
                return True
    # On File, but no menu: that is the program's fault.
    return first is not None and not opened


def answers_after(path, since):
    """Whether the program has drawn something for a new size."""
    asked = False
    for sent, kind, _, name, _ in messages(path, since):
        if kind == "xdg_toplevel" and name == "configure":
            asked = True
        elif asked and sent and kind == "wl_surface" and name == "attach":
            return True
    return False
