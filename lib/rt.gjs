golem rt

import rt_native as qt

pub fn application(): int { ret qt::rt_application_new() }
pub fn exec(): int { ret qt::rt_application_exec() }
pub fn quit() { qt::rt_application_quit() }
pub fn process_events() { qt::rt_process_events() }

pub fn window(title: string, width: int, height: int): int {
    ret qt::rt_window_new(title, width, height)
}
pub fn set_window_title(target: int, title: string) {
    qt::rt_window_set_title(target, title)
}
pub fn set_window_icon(target: int, path: string) {
    qt::rt_window_set_icon(target, path)
}

pub fn widget(): int { ret qt::rt_widget_new() }
pub fn label(text: string): int { ret qt::rt_label_new(text) }
pub fn button(text: string): int { ret qt::rt_button_new(text) }
pub fn line_edit(text: string): int { ret qt::rt_line_edit_new(text) }
pub fn text_edit(text: string): int { ret qt::rt_text_edit_new(text) }
pub fn code_editor(text: string): int { ret qt::rt_code_editor_new(text) }
pub fn terminal(): int { ret qt::rt_terminal_new() }
pub fn checkbox(text: string): int { ret qt::rt_checkbox_new(text) }
pub fn combobox(): int { ret qt::rt_combobox_new() }
pub fn slider(horizontal: bool): int { ret qt::rt_slider_new(horizontal) }
pub fn progress_bar(): int { ret qt::rt_progress_new() }
pub fn scroll_area(): int { ret qt::rt_scroll_area_new() }

pub fn splitter(horizontal: bool): int { ret qt::rt_splitter_new(horizontal) }
pub fn splitter_add(target: int, child: int): int {
    ret qt::rt_splitter_add(target, child)
}
pub fn splitter_set_sizes(target: int, first_size: int, second_size: int) {
    qt::rt_splitter_set_sizes(target, first_size, second_size)
}
pub fn splitter_set_stretch(target: int, index: int, stretch: int) {
    qt::rt_splitter_set_stretch(target, index, stretch)
}

pub fn tab_widget(): int { ret qt::rt_tab_widget_new() }
pub fn tab_add(target: int, child: int, title: string): int {
    ret qt::rt_tab_add(target, child, title)
}
pub fn tab_remove(target: int, index: int) { qt::rt_tab_remove(target, index) }
pub fn tab_count(target: int): int { ret qt::rt_tab_count(target) }
pub fn tab_current_index(target: int): int { ret qt::rt_tab_current_index(target) }
pub fn tab_set_current_index(target: int, index: int) {
    qt::rt_tab_set_current_index(target, index)
}
pub fn tab_set_title(target: int, index: int, title: string) {
    qt::rt_tab_set_title(target, index, title)
}
pub fn tab_set_tooltip(target: int, index: int, tooltip: string) {
    qt::rt_tab_set_tooltip(target, index, tooltip)
}
pub fn tab_set_closable(target: int, closable: bool) {
    qt::rt_tab_set_closable(target, closable)
}
pub fn tab_last_close_index(target: int): int {
    ret qt::rt_tab_last_close_index(target)
}
pub fn tab_on_changed(target: int, callback): int {
    ret qt::rt_tab_on_changed(target, callback)
}
pub fn tab_on_close_requested(target: int, callback): int {
    ret qt::rt_tab_on_close_requested(target, callback)
}

pub fn tree_widget(): int { ret qt::rt_tree_widget_new() }
pub fn tree_clear(target: int) { qt::rt_tree_clear(target) }
pub fn tree_add_root(target: int, text: string, data: string): int {
    ret qt::rt_tree_add_root(target, text, data)
}
pub fn tree_add_child(parent: int, text: string, data: string): int {
    ret qt::rt_tree_add_child(parent, text, data)
}
pub fn tree_item_set_icon_type(item: int, is_directory: bool) {
    qt::rt_tree_item_set_icon_type(item, is_directory)
}
pub fn tree_expand_item(target: int, item: int) {
    qt::rt_tree_expand_item(target, item)
}
pub fn tree_selected_data(target: int): string {
    ret qt::rt_tree_selected_data(target)
}
pub fn tree_selected_label(target: int): string {
    ret qt::rt_tree_selected_label(target)
}
pub fn tree_on_item_clicked(target: int, callback): int {
    ret qt::rt_tree_on_item_clicked(target, callback)
}
pub fn tree_on_item_double_clicked(target: int, callback): int {
    ret qt::rt_tree_on_item_double_clicked(target, callback)
}

pub fn list_widget(): int { ret qt::rt_list_widget_new() }
pub fn list_clear(target: int) { qt::rt_list_clear(target) }
pub fn list_add_item(target: int, text: string, data: string): int {
    ret qt::rt_list_add_item(target, text, data)
}
pub fn list_selected_index(target: int): int {
    ret qt::rt_list_selected_index(target)
}
pub fn list_selected_data(target: int): string {
    ret qt::rt_list_selected_data(target)
}
pub fn list_on_item_clicked(target: int, callback): int {
    ret qt::rt_list_on_item_clicked(target, callback)
}
pub fn list_on_item_activated(target: int, callback): int {
    ret qt::rt_list_on_item_activated(target, callback)
}

pub fn vbox(): int { ret qt::rt_vbox_new() }
pub fn hbox(): int { ret qt::rt_hbox_new() }
pub fn grid(): int { ret qt::rt_grid_new() }
pub fn set_layout(target: int, value: int): int {
    ret qt::rt_widget_set_layout(target, value)
}
pub fn add(layout: int, child: int): int { ret qt::rt_layout_add(layout, child) }
pub fn grid_add(layout: int, child: int, row: int, column: int,
                row_span: int, column_span: int): int {
    ret qt::rt_grid_add(layout, child, row, column, row_span, column_span)
}
pub fn set_spacing(layout: int, spacing: int) {
    qt::rt_layout_set_spacing(layout, spacing)
}
pub fn set_margins(layout: int, left: int, top: int, right: int, bottom: int) {
    qt::rt_layout_set_margins(layout, left, top, right, bottom)
}
pub fn set_scroll_content(area: int, content: int): int {
    ret qt::rt_scroll_set_widget(area, content)
}
pub fn set_scroll_position(area: int, horizontal: bool, value: int) {
    qt::rt_scroll_set_position(area, horizontal, value)
}

pub fn show(target: int) { qt::rt_widget_show(target) }
pub fn hide(target: int) { qt::rt_widget_hide(target) }
pub fn close(target: int) { qt::rt_widget_close(target) }
pub fn destroy(target: int) { qt::rt_widget_destroy(target) }
pub fn set_visible(target: int, visible: bool) {
    qt::rt_widget_set_visible(target, visible)
}
pub fn is_visible(target: int): bool { ret qt::rt_widget_is_visible(target) }
pub fn set_focus(target: int) { qt::rt_widget_set_focus(target) }
pub fn set_enabled(target: int, enabled: bool) {
    qt::rt_widget_set_enabled(target, enabled)
}
pub fn set_size(target: int, width: int, height: int) {
    qt::rt_widget_set_size(target, width, height)
}
pub fn set_min_size(target: int, width: int, height: int) {
    qt::rt_widget_set_min_size(target, width, height)
}
pub fn set_tooltip(target: int, text: string) {
    qt::rt_widget_set_tooltip(target, text)
}
pub fn set_name(target: int, name: string) {
    qt::rt_widget_set_name(target, name)
}
pub fn set_class(target: int, class_name: string) {
    qt::rt_widget_set_class(target, class_name)
}

pub fn set_label_text(target: int, text: string) {
    qt::rt_label_set_text(target, text)
}
pub fn set_button_text(target: int, text: string) {
    qt::rt_button_set_text(target, text)
}
pub fn set_line_edit_text(target: int, text: string) {
    qt::rt_line_edit_set_text(target, text)
}
pub fn set_line_edit_placeholder(target: int, text: string) {
    qt::rt_line_edit_set_placeholder(target, text)
}
pub fn line_edit_text(target: int): string { ret qt::rt_line_edit_text(target) }
pub fn line_edit_on_return(target: int, callback): int {
    ret qt::rt_line_edit_on_return(target, callback)
}
pub fn line_edit_on_changed(target: int, callback): int {
    ret qt::rt_line_edit_on_changed(target, callback)
}
pub fn set_text_edit_text(target: int, text: string) {
    qt::rt_text_edit_set_text(target, text)
}
pub fn text_edit_text(target: int): string { ret qt::rt_text_edit_text(target) }
pub fn set_text_edit_read_only(target: int, read_only: bool) {
    qt::rt_text_edit_set_read_only(target, read_only)
}

pub fn editor_insert_text(target: int, text: string) {
    qt::rt_editor_insert_text(target, text)
}
pub fn editor_undo(target: int) { qt::rt_editor_undo(target) }
pub fn editor_redo(target: int) { qt::rt_editor_redo(target) }
pub fn editor_is_modified(target: int): bool {
    ret qt::rt_editor_is_modified(target)
}
pub fn editor_set_modified(target: int, modified: bool) {
    qt::rt_editor_set_modified(target, modified)
}
pub fn editor_cursor_line(target: int): int {
    ret qt::rt_editor_cursor_line(target)
}
pub fn editor_cursor_column(target: int): int {
    ret qt::rt_editor_cursor_column(target)
}
pub fn editor_goto_line(target: int, line: int) {
    qt::rt_editor_goto_line(target, line)
}
pub fn editor_set_font_size(target: int, pt: int) {
    qt::rt_editor_set_font_size(target, pt)
}
pub fn editor_font_size(target: int): int {
    ret qt::rt_editor_font_size(target)
}
pub fn editor_context_text(target: int): string {
    ret qt::rt_editor_context_text(target)
}
pub fn editor_set_completions(target: int, words_nl: string) {
    qt::rt_editor_set_completions(target, words_nl)
}
pub fn editor_clear_diagnostics(target: int) {
    qt::rt_editor_clear_diagnostics(target)
}
pub fn editor_add_diagnostic(target: int, line: int, message: string, is_error: bool) {
    qt::rt_editor_add_diagnostic(target, line, message, is_error)
}
pub fn editor_find_next(target: int, query: string, case_sensitive: bool): bool {
    ret qt::rt_editor_find_next(target, query, case_sensitive)
}
pub fn editor_replace(target: int, query: string, replacement: string,
                      case_sensitive: bool): int {
    ret qt::rt_editor_replace(target, query, replacement, case_sensitive)
}
pub fn editor_replace_all(target: int, query: string, replacement: string,
                          case_sensitive: bool): int {
    ret qt::rt_editor_replace_all(target, query, replacement, case_sensitive)
}
pub fn editor_on_text_changed(target: int, callback): int {
    ret qt::rt_editor_on_text_changed(target, callback)
}
pub fn editor_on_cursor_changed(target: int, callback): int {
    ret qt::rt_editor_on_cursor_changed(target, callback)
}

pub fn terminal_send(target: int, command: string) {
    qt::rt_terminal_send(target, command)
}
pub fn terminal_output(target: int): string { ret qt::rt_terminal_output(target) }
pub fn terminal_run_goscript(target: int, path: string) {
    qt::rt_terminal_run_goscript(target, path)
}
pub fn terminal_set_cwd(target: int, path: string) {
    qt::rt_terminal_set_cwd(target, path)
}
pub fn terminal_clear(target: int) { qt::rt_terminal_clear(target) }
pub fn terminal_interrupt(target: int) { qt::rt_terminal_interrupt(target) }

pub fn set_checked(target: int, checked: bool) {
    qt::rt_checkbox_set_checked(target, checked)
}
pub fn is_checked(target: int): bool { ret qt::rt_checkbox_is_checked(target) }
pub fn add_item(target: int, text: string): int {
    ret qt::rt_combobox_add_item(target, text)
}
pub fn combobox_current_index(target: int): int {
    ret qt::rt_combobox_current_index(target)
}
pub fn combobox_set_current_index(target: int, index: int) {
    qt::rt_combobox_set_current_index(target, index)
}
pub fn combobox_on_changed(target: int, callback): int {
    ret qt::rt_combobox_on_changed(target, callback)
}
pub fn set_slider_range(target: int, minimum: int, maximum: int) {
    qt::rt_slider_set_range(target, minimum, maximum)
}
pub fn set_slider_value(target: int, value: int) {
    qt::rt_slider_set_value(target, value)
}
pub fn slider_value(target: int): int { ret qt::rt_slider_value(target) }
pub fn set_progress_range(target: int, minimum: int, maximum: int) {
    qt::rt_progress_set_range(target, minimum, maximum)
}
pub fn set_progress_value(target: int, value: int) {
    qt::rt_progress_set_value(target, value)
}

pub fn on_click(target: int, callback): int {
    ret qt::rt_button_on_click(target, callback)
}
pub fn on_toggle(target: int, callback): int {
    ret qt::rt_checkbox_on_toggle(target, callback)
}
pub fn click(target: int): int { ret qt::rt_button_click(target) }
pub fn shortcut(target: int, sequence: string, callback): int {
    ret qt::rt_shortcut_new(target, sequence, callback)
}
pub fn after(milliseconds: int, callback): int {
    ret qt::rt_timer_after(milliseconds, callback)
}

pub fn set_gcss(target: int, source: string): int {
    ret qt::rt_widget_set_gcss(target, source)
}
pub fn set_application_gcss(source: string): int {
    ret qt::rt_application_set_gcss(source)
}
pub fn load_gcss(path: string): int { ret qt::rt_gcss_load_file(path) }
pub fn open_file_dialog(title: string, filter: string): string {
    ret qt::rt_open_file_dialog(title, filter)
}
pub fn save_file_dialog(title: string, filter: string): string {
    ret qt::rt_save_file_dialog(title, filter)
}
pub fn open_directory_dialog(title: string): string {
    ret qt::rt_open_directory_dialog(title)
}
pub fn message_info(title: string, text: string) {
    qt::rt_message_info(title, text)
}
pub fn message_confirm(title: string, text: string): int {
    ret qt::rt_message_confirm(title, text)
}
pub fn prompt_text(title: string, label_text: string, initial: string): string {
    ret qt::rt_prompt_text(title, label_text, initial)
}

pub fn list_dir_entries(path: string): string {
    ret qt::rt_list_dir_entries(path)
}
pub fn is_dir(path: string): bool { ret qt::rt_is_dir(path) }
pub fn path_name(path: string): string { ret qt::rt_path_name(path) }
pub fn parent_dir(path: string): string { ret qt::rt_parent_dir(path) }
pub fn create_dir(path: string): bool { ret qt::rt_create_dir(path) }
pub fn rename_path(old_path: string, new_path: string): bool {
    ret qt::rt_rename_path(old_path, new_path)
}
pub fn delete_path(path: string): bool { ret qt::rt_delete_path(path) }
pub fn gd_executable(): string { ret qt::rt_gd_executable() }
pub fn run_capture(program: string, args_nl: string, cwd: string): string {
    ret qt::rt_run_capture(program, args_nl, cwd)
}
pub fn last_exit_code(): int { ret qt::rt_last_exit_code() }
