// The shopping list of shopping.c in Rust, without any crate.
//
//     rustc shopping.rs $(pkg-config --libs-only-L twotone)
use std::ffi::{c_char, c_int, CStr, CString};
use std::process::ExitCode;
use std::ptr::null_mut;

/// What twotone.h says about tt_event.
#[repr(C)]
#[derive(Default)]
struct Event {
    kind: i32,
    window: i32,
    item: i32,
    key: i32,
    modifiers: i32,
    x: i32,
    y: i32,
    fd: i32,
    age: i32,
    value: i32,
    reserved: [i32; 6],
}

const API_1: c_int = 1;
const COLOURS_2: c_int = 2;
const PRESS: i32 = 1;
const CLOSE: i32 = 2;
const CHANGE: i32 = 6;
const ACTIVATE: i32 = 7;
const KEY_DELETE: c_int = 127;
const CTRL: c_int = 2;

// With "edition 2024", Rust wants `unsafe extern "C"` here. Older ones do not know that yet.
#[link(name = "twotone")]
extern "C" {
    fn tt_init(api_version: c_int) -> c_int;
    fn tt_quit();
    fn tt_error_text(error: c_int) -> *const c_char;
    fn tt_set_application(id: *const c_char) -> c_int;
    fn tt_window(title: *const c_char, colours: c_int) -> c_int;
    fn tt_show(window: c_int) -> c_int;
    fn tt_menu(window: c_int, title: *const c_char) -> c_int;
    fn tt_menu_item(menu: c_int, text: *const c_char) -> c_int;
    fn tt_grid(parent: c_int, columns: c_int) -> c_int;
    fn tt_field(parent: c_int, text: *const c_char) -> c_int;
    fn tt_button(parent: c_int, text: *const c_char) -> c_int;
    fn tt_list(parent: c_int) -> c_int;
    fn tt_label(parent: c_int, text: *const c_char) -> c_int;
    fn tt_set_hint(item: c_int, hint: *const c_char) -> c_int;
    fn tt_weight(item: c_int, columns: c_int, rows: c_int) -> c_int;
    fn tt_set_size(item: c_int, width: c_int, height: c_int) -> c_int;
    fn tt_set_key(item: c_int, key: c_int, modifiers: c_int) -> c_int;
    fn tt_set_focus(item: c_int) -> c_int;
    fn tt_set_enabled(item: c_int, enabled: c_int) -> c_int;
    fn tt_set_text(item: c_int, text: *const c_char) -> c_int;
    fn tt_text(item: c_int, buffer: *mut c_char, size: c_int) -> c_int;
    fn tt_value(item: c_int, value: *mut c_int) -> c_int;
    fn tt_add(item: c_int, text: *const c_char) -> c_int;
    fn tt_remove(item: c_int, entry: c_int) -> c_int;
    fn tt_count(item: c_int) -> c_int;
    fn tt_wait(event: *mut Event, timeout_ms: c_int) -> c_int;
}

/// A negative number is an error.
fn checked(result: c_int) -> Result<c_int, String> {
    if result >= 0 {
        return Ok(result);
    }
    // SAFETY: the library returns a constant text for every number.
    Err(unsafe { CStr::from_ptr(tt_error_text(result)) }.to_string_lossy().into_owned())
}

/// The library copies every text that it gets. A zero ends it, as in C.
fn c(text: &str) -> CString {
    CString::new(text.split('\0').next().unwrap_or("")).unwrap_or_default()
}

struct ShoppingList {
    field: c_int,
    add: c_int,
    list: c_int,
    remove: c_int,
    counted: c_int,
    quit: c_int,
}

// SAFETY, for all calls below: they come from one thread, texts live until the call returns, and
// the library checks every handle.
impl ShoppingList {
    fn new() -> Result<Self, String> {
        unsafe {
            let window = checked(tt_window(c("Shopping list").as_ptr(), COLOURS_2))?;
            let menu = checked(tt_menu(window, c("File").as_ptr()))?;
            let quit = checked(tt_menu_item(menu, c("Quit").as_ptr()))?;
            checked(tt_set_key(quit, 'q' as c_int, CTRL))?;

            // The field takes the space that is left over, the button only what it needs.
            let top = checked(tt_grid(window, 2))?;
            let field = checked(tt_field(top, c("").as_ptr()))?;
            checked(tt_set_hint(field, c("What do you need?").as_ptr()))?;
            checked(tt_weight(field, 1, 0))?;
            let add = checked(tt_button(top, c("Add").as_ptr()))?;

            let list = checked(tt_list(window))?;
            checked(tt_set_size(list, 360, 200))?;

            let bottom = checked(tt_grid(window, 2))?;
            let counted = checked(tt_label(bottom, c("").as_ptr()))?;
            checked(tt_weight(counted, 1, 0))?;
            let remove = checked(tt_button(bottom, c("Remove").as_ptr()))?;
            checked(tt_set_key(remove, KEY_DELETE, 0))?;

            let shopping = ShoppingList { field, add, list, remove, counted, quit };
            shopping.show_count()?;
            checked(tt_set_focus(field))?;
            checked(tt_show(window))?;
            Ok(shopping)
        }
    }

    fn chosen(&self) -> Result<c_int, String> {
        let mut entry = -1;
        checked(unsafe { tt_value(self.list, &mut entry) })?;
        Ok(entry)
    }

    fn show_count(&self) -> Result<(), String> {
        let count = checked(unsafe { tt_count(self.list) })?;
        let text = format!("{count} thing{}", if count == 1 { "" } else { "s" });
        let is_chosen = self.chosen()? >= 0;
        checked(unsafe { tt_set_text(self.counted, c(&text).as_ptr()) })?;
        checked(unsafe { tt_set_enabled(self.remove, is_chosen.into()) })?;
        Ok(())
    }

    fn add_thing(&self) -> Result<(), String> {
        let length = checked(unsafe { tt_text(self.field, null_mut(), 0) })?;
        let mut text = vec![0u8; length as usize + 1];
        if length == 0 {
            return Ok(());
        }
        checked(unsafe { tt_text(self.field, text.as_mut_ptr().cast(), length + 1) })?;
        checked(unsafe { tt_add(self.list, text.as_ptr().cast()) })?;
        checked(unsafe { tt_set_text(self.field, c("").as_ptr()) })?;
        checked(unsafe { tt_set_focus(self.field) })?;
        self.show_count()
    }

    fn remove_thing(&self) -> Result<(), String> {
        let chosen = self.chosen()?;
        if chosen >= 0 {
            checked(unsafe { tt_remove(self.list, chosen) })?;
        }
        self.show_count()
    }

    fn run(&self) -> Result<(), String> {
        let mut event = Event::default();
        loop {
            checked(unsafe { tt_wait(&mut event, -1) })?;
            match (event.kind, event.item) {
                (CLOSE, _) => return Ok(()),
                (PRESS, item) if item == self.quit => return Ok(()),
                (PRESS, item) if item == self.add => self.add_thing()?,
                (ACTIVATE, item) if item == self.field => self.add_thing()?,
                (PRESS, item) if item == self.remove => self.remove_thing()?,
                (CHANGE, item) if item == self.list => self.show_count()?,
                _ => {}
            }
        }
    }
}

fn start() -> Result<(), String> {
    checked(unsafe { tt_init(API_1) })?;
    checked(unsafe { tt_set_application(c("twotone-example-shopping").as_ptr()) })?;
    ShoppingList::new()?.run()
}

fn main() -> ExitCode {
    let result = start();
    unsafe { tt_quit() };
    match result {
        Ok(()) => ExitCode::SUCCESS,
        Err(error) => {
            eprintln!("shopping: {error}");
            ExitCode::FAILURE
        }
    }
}
