// The shopping list of shopping.c in C++.
//
//     c++ shopping.cpp -o shopping $(pkg-config --cflags --libs twotone)
#include <iostream>
#include <stdexcept>
#include <string>
#include <twotone.h>

// Every function returns a negative number if something is wrong.
static int checked(int result)
{
    if (result < 0)
        throw std::runtime_error(tt_error_text(result));
    return result;
}

static std::string text_of(int item)
{
    std::string text(static_cast<size_t>(checked(tt_text(item, nullptr, 0))) + 1, '\0');

    checked(tt_text(item, &text[0], static_cast<int>(text.size())));
    text.pop_back(); // the 0 at the end
    return text;
}

class Toolkit {
public:
    Toolkit() { checked(tt_init(TT_API_1)); }
    ~Toolkit() { tt_quit(); }
    Toolkit(const Toolkit &) = delete;
    Toolkit &operator=(const Toolkit &) = delete;
};

class ShoppingList {
public:
    ShoppingList()
    {
        int window = checked(tt_window("Shopping list", TT_COLOURS_2));
        int menu = checked(tt_menu(window, "File"));

        quit = checked(tt_menu_item(menu, "Quit"));
        checked(tt_set_key(quit, 'q', TT_CTRL));

        // The field takes the space that is left over, the button only what it needs.
        int top = checked(tt_grid(window, 2));
        field = checked(tt_field(top, ""));
        checked(tt_set_hint(field, "What do you need?"));
        checked(tt_weight(field, 1, 0));
        add = checked(tt_button(top, "Add"));

        list = checked(tt_list(window));
        checked(tt_set_size(list, 360, 200));

        int bottom = checked(tt_grid(window, 2));
        counted = checked(tt_label(bottom, ""));
        checked(tt_weight(counted, 1, 0));
        removes = checked(tt_button(bottom, "Remove"));
        checked(tt_set_key(removes, TT_KEY_DELETE, 0));

        show_count();
        checked(tt_set_focus(field));
        checked(tt_show(window));
    }

    void run()
    {
        tt_event event;

        for (;;) {
            checked(tt_wait(&event, -1));
            if (event.type == TT_EVENT_CLOSE ||
                (event.type == TT_EVENT_PRESS && event.item == quit))
                return;
            if ((event.type == TT_EVENT_PRESS && event.item == add) ||
                (event.type == TT_EVENT_ACTIVATE && event.item == field))
                add_thing();
            else if (event.type == TT_EVENT_PRESS && event.item == removes)
                remove_thing();
            else if (event.type == TT_EVENT_CHANGE && event.item == list)
                show_count();
        }
    }

private:
    int field, add, list, removes, counted, quit;

    int chosen() const
    {
        int entry = -1;

        checked(tt_value(list, &entry));
        return entry;
    }

    void show_count()
    {
        int count = checked(tt_count(list));

        checked(tt_set_text(counted,
                            (std::to_string(count) + (count == 1 ? " thing" : " things")).c_str()));
        checked(tt_set_enabled(removes, chosen() >= 0));
    }

    void add_thing()
    {
        std::string text = text_of(field);

        if (text.empty())
            return;
        checked(tt_add(list, text.c_str()));
        checked(tt_set_text(field, ""));
        checked(tt_set_focus(field));
        show_count();
    }

    void remove_thing()
    {
        if (chosen() >= 0)
            checked(tt_remove(list, chosen()));
        show_count();
    }
};

int main()
{
    try {
        Toolkit toolkit;

        checked(tt_set_application("twotone-example-shopping"));
        ShoppingList().run();
    } catch (const std::exception &error) {
        std::cerr << "shopping: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
