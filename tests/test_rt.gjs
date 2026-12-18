import rt
import time

let callback_count = 0
fn handle_click() {
    callback_count = callback_count + 1
}

rt::application()
let window = rt::window("Rt test", 420, 300)
let root = rt::vbox()
let title = rt::label("Rt / GCSS")
let button = rt::button("Click")
let input = rt::line_edit("hello")
let checkbox = rt::checkbox("enabled")
let scroll = rt::scroll_area()
let scroll_content = rt::widget()
let scroll_layout = rt::vbox()
let progress = rt::progress_bar()
let slider = rt::slider(true)
let combo = rt::combobox()
let editor = rt::text_edit("initial")
let code_editor = rt::code_editor("lt widget = 1\nfn mon_action() { ret widget }\n")
let splitter = rt::splitter(true)
let splitter_left = rt::widget()
let splitter_right = rt::widget()
let terminal = rt::terminal()

rt::set_name(title, "page-title")
rt::set_class(button, "primary")
rt::set_tooltip(button, "Native Qt button")
rt::set_spacing(root, 8)
rt::set_margins(root, 8, 8, 8, 8)

let added_title = rt::add(root, title)
let added_button = rt::add(root, button)
let added_input = rt::add(root, input)
let added_checkbox = rt::add(root, checkbox)
let added_scroll = rt::add(root, scroll)
let added_progress = rt::add(root, progress)
let added_slider = rt::add(root, slider)
let added_combo = rt::add(root, combo)
let added_terminal = rt::add(root, terminal)
let content_added = rt::add(scroll_layout, rt::label("Scrollable content"))
let content_layout_set = rt::set_layout(scroll_content, scroll_layout)
let scroll_content_set = rt::set_scroll_content(scroll, scroll_content)
let splitter_left_added = rt::splitter_add(splitter, splitter_left)
let splitter_right_added = rt::splitter_add(splitter, splitter_right)
rt::splitter_set_sizes(splitter, 240, 160)
rt::editor_set_completions(code_editor, "lt\nmon_action")
rt::editor_goto_line(code_editor, 1)
let editor_context = rt::editor_context_text(code_editor)
let window_layout_set = rt::set_layout(window, root)

rt::set_line_edit_text(input, "Rt ready")
let input_text = rt::line_edit_text(input)
rt::set_text_edit_text(editor, "editable source")
let editor_text = rt::text_edit_text(editor)
rt::set_checked(checkbox, true)
let checkbox_checked = rt::is_checked(checkbox)
rt::add_item(combo, "First")
rt::add_item(combo, "Second")
rt::set_slider_range(slider, 0, 100)
rt::set_slider_value(slider, 42)
let slider_position = rt::slider_value(slider)
rt::set_progress_range(progress, 0, 100)
rt::set_progress_value(progress, 70)

let styled = rt::set_gcss(window, "window { background-color: #20242b; } button.primary { color: white; border-radius: 4px; }")
let malformed_style = rt::set_gcss(window, "button {")
let click_handler_set = rt::on_click(button, handle_click)
rt::show(window)
rt::click(button)
rt::terminal_send(terminal, "printf GS_DESKTOP_TERMINAL_OK")
rt::terminal_send(terminal, "printf '\\033[94mGS_DESKTOP_ANSI_OK\\033[0m\\n'")
time::sleep(1)
rt::process_events()
let terminal_output = rt::terminal_output(terminal)

if added_title == 1 && added_button == 1 && added_input == 1 &&
   added_checkbox == 1 && added_scroll == 1 && added_progress == 1 &&
   added_slider == 1 && added_combo == 1 && added_terminal == 1 && content_added == 1 &&
   content_layout_set == 1 && scroll_content_set == 1 && window_layout_set == 1 &&
   splitter_left_added == 1 && splitter_right_added == 1 &&
   input_text == "Rt ready" && checkbox_checked == true && slider_position == 42 &&
   editor_text == "editable source" &&
   terminal_output.contains("GS_DESKTOP_TERMINAL_OK") &&
   terminal_output.contains("GS_DESKTOP_ANSI_OK") &&
   editor_context.contains("variable Goscript modifiable") &&
   styled == 1 && malformed_style == 0 && click_handler_set == 1 &&
   callback_count == 1 {
    print("OK Rt code editor, completion, context help, splitters, terminal and GCSS")
} else {
    print("FAIL Rt Qt integration")
}

rt::destroy(terminal)
rt::destroy(splitter)
rt::close(window)
