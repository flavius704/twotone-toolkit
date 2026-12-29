"""What passed between Sway and our program, from the log of WAYLAND_DEBUG."""
import re

EVENT = re.compile(r"^\[ *[\d.:]+\] (?:\{[^}]*\} )?( -> )?(\w+)[#@](\d+)\.(\w+)\((.*)\)")


def messages(path, since=0):
    """(sent by us, object, name, [arguments]) after that many bytes. Objects are
    written as in the arguments, such as wl_surface#3."""
    with open(path, errors="replace") as file:
        file.seek(since)
        for line in file:
            found = EVENT.match(line)
            if found:
                sent, kind, number, name, rest = found.groups()
                yield bool(sent), f"{kind}#{number}", name, rest.replace("@", "#").split(", ")


def new_object(values):
    """From "new id wl_buffer#16"."""
    return next((each.split()[-1] for each in values if each.startswith("new id ")), None)


def has_keyboard(path):
    """What the server said last. Without an "enter" it sends no keys, and a program cannot
    ask for them."""
    last = None
    for sent, thing, name, _ in messages(path):
        if not sent and thing.startswith("wl_keyboard#") and name in ("enter", "leave"):
            last = name
    return last == "enter"


def left_menu_open(path):
    """A menu that is open when we lose the keyboard has to close. One that the user opens
    with the mouse after that is as it should be: Sway does not say anything more."""
    popups, had_to_close = set(), set()
    for sent, thing, name, values in messages(path):
        if sent and name == "get_popup":
            popups.add(new_object(values))
        elif sent and thing.startswith("xdg_popup#") and name == "destroy":
            popups.discard(thing)
            had_to_close.discard(thing)
        elif not sent and thing.startswith("wl_keyboard#") and name in ("enter", "leave"):
            had_to_close = set(popups) if name == "leave" else set()
    return bool(had_to_close)


def two_sizes_by_turns(path, since):
    """Sway asks for one size, then another, then the first again, and so on. The
    window jumps, and no click can hit. It starts when a program answers later
    than Sway waits while its size changes quickly; KCalc has it as well."""
    sizes = [tuple(values[:2]) for sent, _, name, values in messages(path, since)
             if not sent and name == "configure" and len(values) == 3]
    sizes = [size for i, size in enumerate(sizes) if i == 0 or size != sizes[i - 1]]
    turns = 0
    for i in range(2, len(sizes)):
        turns = turns + 1 if sizes[i] == sizes[i - 2] else 0
        if turns >= 6:
            return True
    return False


def answered_with_old_picture(path):
    """How often we agreed to a size and then showed a picture of another. For a window
    that lies free, a size is only a wish: the picture may be as large as the least size that
    we told the server. But only at once. After one of the size it asked for, the server has
    two sizes under way, and can ask for them by turns. "Free" is here: at most one state. With
    two, it fills the screen, or the user drags its edge: the log only has their number."""
    surface_of, buffer_size, asked, agreed, shown, pending, scale = {}, {}, {}, {}, {}, {}, {}
    least, is_free, is_new, is_due = {}, {}, {}, {}
    wrong = 0
    output, output_scale = (0, 0), 1
    for sent, thing, name, values in messages(path):
        if name == "mode" and thing.startswith("wl_output#"):
            output = int(values[1]), int(values[2])
        elif name == "scale" and thing.startswith("wl_output#"):
            output_scale = int(values[0])
        if name == "get_xdg_surface":
            surface_of[new_object(values)] = values[1]
            # Numbers are used again: this one may have been another window.
            for each in (asked, agreed, shown, pending, scale, least, is_free, is_new,
                         is_due):
                each.pop(values[1], None)
        elif name == "get_toplevel":
            surface_of[new_object(values)] = surface_of[thing]
        elif name == "create_buffer":
            buffer_size[new_object(values)] = int(values[2]), int(values[3])
        elif name == "configure" and thing.startswith("xdg_toplevel#"):
            asked[surface_of[thing]] = int(values[0]), int(values[1])
            fills = tuple(side // max(output_scale, 1) for side in output)
            is_free[surface_of[thing]] = values[2] in ("array[0]", "array[4]") or \
                values[2] == "array[8]" and asked[surface_of[thing]] != fills
        elif name == "set_min_size":
            least[surface_of[thing]] = int(values[0]), int(values[1])
        elif name == "ack_configure":
            agreed[surface_of[thing]] = asked.get(surface_of[thing], (0, 0))
            is_due[surface_of[thing]] = True
        elif name == "set_buffer_scale":
            scale[thing] = int(values[0])
        elif name == "attach":
            pending[thing] = buffer_size.get(values[0])
            is_new[thing] = True
        elif sent and name == "commit":
            shown[thing] = pending.get(thing, shown.get(thing))
            size = agreed.get(thing, (0, 0))
            larger = tuple(map(max, size, least.get(thing, (0, 0))))
            density = scale.get(thing, 1)
            if is_free.get(thing) and is_new.get(thing) and is_due.get(thing) and \
                    shown[thing] == tuple(side * density for side in larger):
                size = agreed[thing] = larger
            if is_new.get(thing):
                is_due[thing] = False
            is_new[thing] = False
            if 0 not in size and shown[thing] is not None and \
                    shown[thing] != tuple(side * density for side in size):
                wrong += 1
    return wrong
