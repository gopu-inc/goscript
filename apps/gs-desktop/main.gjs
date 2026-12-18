import rt
import io
import os
import .goscript_meta as meta
import build
import compiler

lt g_project_dir = os::getcwd()
lt g_window = 0
lt g_main_splitter = 0
lt g_sidebar_panel = 0
lt g_sidebar_splitter = 0
lt g_workspace_splitter = 0
lt g_bottom_panel = 0
lt g_bottom_tabs = 0
lt g_help_panel = 0
lt g_tabs = 0
lt g_tree = 0
lt g_filter_input = 0
lt g_outline_list = 0
lt g_problems_list = 0
lt g_path_bar = 0
lt g_find_bar = 0
lt g_find_input = 0
lt g_replace_input = 0
lt g_find_case_cb = 0
lt g_terminal = 0
lt g_status_left = 0
lt g_status_cursor = 0
lt g_status_syntax = 0

lt g_tab_editors = dict { }
lt g_tab_paths = dict { }
lt g_tab_dirty = dict { }
lt g_tab_untitled_seq = 1
lt g_suppress_tab_events = false
lt g_sidebar_visible = true
lt g_bottom_visible = true
lt g_find_visible = false
lt g_template_combo = 0
lt g_theme_combo = 0
lt g_extension_id = 0
lt g_current_theme = 0
lt g_theme_apply_ok = 0
lt g_tree_count = 0

fn set_status(msg: string) {
    if g_status_left != 0 {
        rt::set_label_text(g_status_left, msg)
    }
}

fn current_tab_index(): int {
    if g_tabs == 0 { ret -1 }
    ret rt::tab_current_index(g_tabs)
}

fn current_editor(): int {
    lt idx = current_tab_index()
    if idx < 0 { ret 0 }
    ret g_tab_editors[idx]
}

fn tab_display_title(idx: int): string {
    lt path = g_tab_paths[idx]
    muts name = ""
    if path == "" || path == 0 {
        name = "sans-titre.gjs"
    } else {
        name = rt::path_name(path)
        if name == "" { name = path }
    }
    if g_tab_dirty[idx] == true {
        ret name + " ●"
    }
    ret name
}

fn refresh_window_title() {
    lt idx = current_tab_index()
    lt proj_name = rt::path_name(g_project_dir)
    if idx < 0 {
        rt::set_window_title(g_window, "GS Desktop — " + proj_name)
        ret
    }
    lt label = tab_display_title(idx)
    rt::set_window_title(g_window, label + " — " + proj_name + " — GS Desktop")
}

fn refresh_cursor_status() {
    lt ed = current_editor()
    if ed == 0 {
        rt::set_label_text(g_status_cursor, "Ln 1, Col 1")
        ret
    }
    lt ln = rt::editor_cursor_line(ed)
    lt col = rt::editor_cursor_column(ed)
    lt pt = rt::editor_font_size(ed)
    rt::set_label_text(g_status_cursor, "Ln " + ln + ", Col " + col + "  |  " + pt + "pt")
}

fn refresh_context_help() {
    if g_help_panel == 0 { ret }
    lt ed = current_editor()
    if ed == 0 {
        rt::set_text_edit_text(g_help_panel, "AIDE GOSCRIPT\n\nOuvre un fichier ou place le curseur sur un symbole pour afficher son aide.")
        ret
    }
    rt::set_text_edit_text(g_help_panel, rt::editor_context_text(ed))
}

fn refresh_outline() {
    if g_outline_list == 0 { ret }
    rt::list_clear(g_outline_list)
    lt ed = current_editor()
    if ed == 0 { ret }
    lt src = rt::text_edit_text(ed)
    lt outline = meta::extract_outline(src)
    if outline == "" {
        rt::list_add_item(g_outline_list, "(aucun symbole)", "")
        ret
    }
    lt lines = outline.split("\n")
    for entry in lines {
        if (entry.contains("\t")) {
            lt parts = entry.split_once("\t")
            rt::list_add_item(g_outline_list, parts[0], parts[1])
        }
    }
}

fn refresh_completions_for(ed: int) {
    if ed == 0 { ret }
    lt src = rt::text_edit_text(ed)
    rt::editor_set_completions(ed, meta::extract_document_words(src))
}

fn is_ignored_dir(name: string): bool {
    if name == ".git" || name == "__gocache__" || name == "node_modules" || name == "target" {
        ret true
    }
    ret false
}

fn populate_tree_recursive(parent_item: int, dir_path: string, depth: int, filter_lower: string) {
    if depth > 64 || g_tree_count >= 350 { ret }
    lt raw = rt::list_dir_entries(dir_path)
    if raw == "" { ret }
    lt lines = raw.split("\n")
    for line in lines {
        if g_tree_count >= 350 { break }
        if (line.contains("\t")) {
            lt p1 = line.split_once("\t")
            lt kind = p1[0]
            lt rest = p1[1]
            if (rest.contains("\t")) {
                lt p2 = rest.split_once("\t")
                lt entry_name = p2[0]
                lt entry_path = p2[1]

                if kind == "D" {
                    if !(is_ignored_dir(entry_name)) {
                        lt item = 0
                        if parent_item == 0 {
                            item = rt::tree_add_root(g_tree, entry_name, entry_path)
                        } else {
                            item = rt::tree_add_child(parent_item, entry_name, entry_path)
                        }
                        rt::tree_item_set_icon_type(item, true)
                        g_tree_count = g_tree_count + 1
                        populate_tree_recursive(item, entry_path, depth + 1, filter_lower)
                    }
                } else {
                    muts include_file = true
                    if filter_lower != "" {
                        lt name_low = gs_string_lower(entry_name, 0)
                        include_file = (name_low.contains(filter_lower))
                    }
                    if include_file {
                        lt item = 0
                        if parent_item == 0 {
                            item = rt::tree_add_root(g_tree, entry_name, entry_path)
                        } else {
                            item = rt::tree_add_child(parent_item, entry_name, entry_path)
                        }
                        rt::tree_item_set_icon_type(item, false)
                        g_tree_count = g_tree_count + 1
                    }
                }
            }
        }
    }
}

fn refresh_project() {
    if g_tree == 0 { ret }
    rt::tree_clear(g_tree)
    muts filter_text = ""
    if g_filter_input != 0 {
        filter_text = gs_string_lower(gs_string_trim(rt::line_edit_text(g_filter_input)), 0)
    }
    lt root_label = rt::path_name(g_project_dir)
    if root_label == "" { root_label = g_project_dir }
    lt root_item = rt::tree_add_root(g_tree, root_label, g_project_dir)
    rt::tree_item_set_icon_type(root_item, true)
    g_tree_count = 1
    populate_tree_recursive(root_item, g_project_dir, 0, filter_text)
    rt::tree_expand_item(g_tree, root_item)
}

fn temp_check_path(): string {
    lt tmp_env = os::getenv("TMPDIR")
    muts base = "/tmp"
    if tmp_env != "" { base = tmp_env }
    ret base + "/gs_desktop_syntax_check.gjs"
}

fn run_syntax_check(): bool {
    lt idx = current_tab_index()
    if idx < 0 { ret true }
    lt ed = g_tab_editors[idx]
    if ed == 0 { ret true }

    lt path = g_tab_paths[idx]
    lt src = rt::text_edit_text(ed)
    muts target = path
    muts used_temp = false
    if target == "" || target == 0 || g_tab_dirty[idx] == true {
        target = temp_check_path()
        io::write_file(target, src)
        used_temp = true
    }

    lt gd_bin = rt::gd_executable()
    lt check_out = rt::run_capture(gd_bin, "--check\n" + target, g_project_dir)
    lt code = rt::last_exit_code()
    if used_temp {
        os::remove(target)
    }

    rt::editor_clear_diagnostics(ed)
    rt::list_clear(g_problems_list)

    if code == 0 {
        rt::list_add_item(g_problems_list, "✓ Aucun problème détecté — syntaxe valide", "")
        rt::set_label_text(g_status_syntax, "Syntaxe : OK")
        ret true
    }

    lt parsed = meta::parse_check_errors(check_out)
    muts err_count = 0
    if parsed != "" {
        lt lines = parsed.split("\n")
        for item in lines {
            if (item.contains("\t")) {
                lt parts = item.split_once("\t")
                lt ln = atoi(parts[0])
                lt msg = parts[1]
                rt::editor_add_diagnostic(ed, ln, msg, true)
                rt::list_add_item(g_problems_list, "✗ Ligne " + ln + " : " + msg, "" + ln)
                err_count = err_count + 1
            }
        }
    }
    if err_count == 0 {
        rt::editor_add_diagnostic(ed, 1, gs_string_trim(check_out), true)
        rt::list_add_item(g_problems_list, "✗ " + gs_string_trim(check_out), "1")
        err_count = 1
    }
    rt::set_label_text(g_status_syntax, "Syntaxe : " + err_count + " erreur(s)")
    ret false
}

fn sync_active_tab() {
    lt idx = current_tab_index()
    if idx < 0 {
        rt::set_line_edit_text(g_path_bar, "")
        refresh_outline()
        refresh_cursor_status()
        refresh_window_title()
        ret
    }
    lt path = g_tab_paths[idx]
    if path == 0 {
        rt::set_line_edit_text(g_path_bar, "")
    } else {
        rt::set_line_edit_text(g_path_bar, path)
    }
    lt ed = g_tab_editors[idx]
    refresh_completions_for(ed)
    refresh_outline()
    refresh_cursor_status()
    refresh_window_title()
}

fn on_active_text_changed() {
    if g_suppress_tab_events { ret }
    lt idx = current_tab_index()
    if idx < 0 { ret }
    if g_tab_dirty[idx] != true {
        g_tab_dirty[idx] = true
        rt::tab_set_title(g_tabs, idx, tab_display_title(idx))
        refresh_window_title()
    }
    refresh_completions_for(g_tab_editors[idx])
    refresh_outline()
}

fn on_active_cursor_changed() {
    refresh_cursor_status()
    refresh_context_help()
}

fn open_new_tab(path: string, content: string, explicit_title: string) {
    if path != "" {
        lt count = rt::tab_count(g_tabs)
        muts i = 0
        while i < count {
            if g_tab_paths[i] == path {
                rt::tab_set_current_index(g_tabs, i)
                sync_active_tab()
                rt::set_focus(g_tab_editors[i])
                ret
            }
            i = i + 1
        }
    }

    g_suppress_tab_events = true
    lt ed = rt::code_editor(content)
    rt::set_name(ed, "goscript-editor")
    rt::editor_set_modified(ed, false)
    rt::editor_on_text_changed(ed, on_active_text_changed)
    rt::editor_on_cursor_changed(ed, on_active_cursor_changed)

    muts title = explicit_title
    if title == "" {
        if path != "" {
            title = rt::path_name(path)
        } else {
            title = "sans-titre-" + g_tab_untitled_seq + ".gjs"
            g_tab_untitled_seq = g_tab_untitled_seq + 1
        }
    }

    lt new_idx = rt::tab_add(g_tabs, ed, title)
    g_tab_editors[new_idx] = ed
    g_tab_paths[new_idx] = path
    g_tab_dirty[new_idx] = false
    if path != "" {
        rt::tab_set_tooltip(g_tabs, new_idx, path)
    } else {
        rt::tab_set_tooltip(g_tabs, new_idx, title)
    }
    rt::tab_set_current_index(g_tabs, new_idx)
    g_suppress_tab_events = false

    sync_active_tab()
    if path != "" || gs_string_trim(content) != "" {
        run_syntax_check()
    } else {
        rt::list_clear(g_problems_list)
        rt::set_label_text(g_status_syntax, "Syntaxe : OK")
    }
    rt::set_focus(ed)
}

fn new_source() {
    open_new_tab("", meta::starter_template("script"), "")
    set_status("Nouveau script GoScript prêt")
}

fn open_file_path(path: string) {
    if path == "" || (rt::is_dir(path)) { ret }
    lt source = io::read_file(path)
    open_new_tab(path, source, rt::path_name(path))
    set_status("Fichier ouvert : " + path)
}

fn open_source() {
    lt path = rt::open_file_dialog("Ouvrir un script GoScript", "GoScript (*.gjs *.gos *.gscript);;Tous les fichiers (*)")
    if path != "" {
        open_file_path(path)
    }
}

fn save_tab_at(idx: int, force_dialog: bool): bool {
    if idx < 0 { ret false }
    lt ed = g_tab_editors[idx]
    if ed == 0 { ret false }

    muts target_path = g_tab_paths[idx]
    if target_path == 0 { target_path = "" }
    lt cur_idx = current_tab_index()
    lt bar_path = gs_string_trim(rt::line_edit_text(g_path_bar))
    if idx == cur_idx && bar_path != "" && !force_dialog {
        target_path = bar_path
    }
    if target_path == "" || force_dialog {
        lt chosen = rt::save_file_dialog("Enregistrer le script GoScript", "GoScript (*.gjs);;Tous les fichiers (*)")
        if chosen == "" {
            set_status("Enregistrement annulé")
            ret false
        }
        target_path = chosen
    }

    lt source = rt::text_edit_text(ed)
    lt saved = io::write_file(target_path, source)
    if saved {
        g_tab_paths[idx] = target_path
        g_tab_dirty[idx] = false
        rt::editor_set_modified(ed, false)
        rt::tab_set_title(g_tabs, idx, tab_display_title(idx))
        rt::tab_set_tooltip(g_tabs, idx, target_path)
        if idx == cur_idx {
            rt::set_line_edit_text(g_path_bar, target_path)
        }
        refresh_window_title()
        refresh_completions_for(ed)
        refresh_project()
        if idx == cur_idx {
            run_syntax_check()
        }
        set_status("Enregistré : " + target_path)
        ret true
    }

    set_status("Échec enregistrement : " + target_path)
    ret false
}

fn save_source(): bool {
    ret save_tab_at(current_tab_index(), false)
}

fn save_source_as() {
    save_tab_at(current_tab_index(), true)
}

fn close_tab_at(idx: int): bool {
    lt count = rt::tab_count(g_tabs)
    if idx < 0 || idx >= count { ret false }

    if g_tab_dirty[idx] == true {
        lt title = tab_display_title(idx)
        lt answer = rt::message_confirm(
            "Modifications non enregistrées",
            "Enregistrer les modifications dans « " + title + " » avant de fermer ?")
        if answer == 2 {
            ret false
        }
        if answer == 1 {
            rt::tab_set_current_index(g_tabs, idx)
            lt ok = save_tab_at(idx, false)
            if !ok { ret false }
        }
    }

    g_suppress_tab_events = true
    rt::tab_remove(g_tabs, idx)
    muts j = idx
    while j < count - 1 {
        g_tab_editors[j] = g_tab_editors[j + 1]
        g_tab_paths[j] = g_tab_paths[j + 1]
        g_tab_dirty[j] = g_tab_dirty[j + 1]
        j = j + 1
    }
    g_suppress_tab_events = false

    if rt::tab_count(g_tabs) == 0 {
        open_new_tab("", meta::starter_template("script"), "")
    } else {
        sync_active_tab()
    }
    ret true
}

fn close_current_tab() {
    close_tab_at(current_tab_index())
}

fn on_tab_close_requested() {
    lt idx = rt::tab_last_close_index(g_tabs)
    close_tab_at(idx)
}

fn on_tab_changed() {
    if g_suppress_tab_events { ret }
    sync_active_tab()
    run_syntax_check()
}

fn run_source() {
    lt idx = current_tab_index()
    if idx < 0 { ret }
    lt saved = save_tab_at(idx, false)
    if !saved { ret }

    lt path = g_tab_paths[idx]
    lt syntax_ok = run_syntax_check()
    if !syntax_ok {
        if !g_bottom_visible {
            g_bottom_visible = true
            rt::set_visible(g_bottom_panel, true)
        }
        rt::tab_set_current_index(g_bottom_tabs, 1)
        set_status("Erreur de syntaxe détectée — voir l'onglet Problèmes")
        ret
    }

    if !g_bottom_visible {
        g_bottom_visible = true
        rt::set_visible(g_bottom_panel, true)
    }
    rt::tab_set_current_index(g_bottom_tabs, 0)
    rt::terminal_run_goscript(g_terminal, path)
    set_status("Exécution : " + path)
}

fn check_syntax_action() {
    lt ok = run_syntax_check()
    if !ok {
        if !g_bottom_visible {
            g_bottom_visible = true
            rt::set_visible(g_bottom_panel, true)
        }
        rt::tab_set_current_index(g_bottom_tabs, 1)
        set_status("Vérification terminée : erreurs détectées")
    } else {
        set_status("Vérification terminée : aucune erreur de syntaxe")
    }
}

fn stop_terminal() {
    rt::terminal_interrupt(g_terminal)
    set_status("Signal d'interruption envoyé (^C)")
}

fn clear_terminal() {
    rt::terminal_clear(g_terminal)
    set_status("Terminal effacé")
}

fn choose_project() {
    lt path = rt::open_directory_dialog("Ouvrir un dossier de projet GoScript")
    if path != "" {
        open_project(path)
    }
}

fn open_project(path: string) {
    if path == "" || !(rt::is_dir(path)) {
        set_status("Dossier de projet inaccessible : " + path)
        ret
    }
    g_project_dir = path
    rt::terminal_set_cwd(g_terminal, g_project_dir)
    refresh_project()
    refresh_window_title()
    set_status("Projet ouvert : " + g_project_dir)
}

fn open_selected_folder() {
    lt sel = rt::tree_selected_data(g_tree)
    if sel == "" || !(rt::is_dir(sel)) {
        set_status("Sélectionne un dossier dans l'explorateur")
        ret
    }
    open_project(sel)
}

fn selected_target_dir(): string {
    lt sel = rt::tree_selected_data(g_tree)
    if sel == "" { ret g_project_dir }
    if (rt::is_dir(sel)) { ret sel }
    ret rt::parent_dir(sel)
}

fn create_new_file_in_project() {
    lt dir = selected_target_dir()
    lt name = rt::prompt_text("Nouveau fichier GoScript", "Nom du fichier :", "nouveau.gjs")
    if name == "" { ret }
    lt full_path = dir + "/" + name
    if (os::exists(full_path)) {
        rt::message_info("Fichier existant", "Le fichier existe déjà : " + full_path)
        ret
    }
    lt ok = io::write_file(full_path, meta::starter_template("script"))
    if ok {
        refresh_project()
        open_file_path(full_path)
        set_status("Fichier créé : " + full_path)
    } else {
        set_status("Impossible de créer : " + full_path)
    }
}

fn create_new_dir_in_project() {
    lt dir = selected_target_dir()
    lt name = rt::prompt_text("Nouveau dossier", "Nom du dossier :", "nouveau_module")
    if name == "" { ret }
    lt full_path = dir + "/" + name
    if (rt::create_dir(full_path)) {
        refresh_project()
        set_status("Dossier créé : " + full_path)
    } else {
        set_status("Impossible de créer le dossier : " + full_path)
    }
}

fn rename_selected_entry() {
    lt sel = rt::tree_selected_data(g_tree)
    if sel == "" || sel == g_project_dir { ret }
    lt current_name = rt::path_name(sel)
    lt new_name = rt::prompt_text("Renommer", "Nouveau nom :", current_name)
    if new_name == "" || new_name == current_name { ret }
    lt parent = rt::parent_dir(sel)
    lt new_path = parent + "/" + new_name
    if (rt::rename_path(sel, new_path)) {
        lt count = rt::tab_count(g_tabs)
        muts i = 0
        while i < count {
            if g_tab_paths[i] == sel {
                g_tab_paths[i] = new_path
                rt::tab_set_title(g_tabs, i, tab_display_title(i))
                rt::tab_set_tooltip(g_tabs, i, new_path)
            } else if gs_string_starts(g_tab_paths[i], sel + "/") == 1 {
                lt suffix = g_tab_paths[i].split_once(sel)
                g_tab_paths[i] = new_path + suffix[1]
                rt::tab_set_title(g_tabs, i, tab_display_title(i))
                rt::tab_set_tooltip(g_tabs, i, g_tab_paths[i])
            }
            i = i + 1
        }
        sync_active_tab()
        refresh_project()
        set_status("Renommé en : " + new_path)
    } else {
        set_status("Échec du renommage")
    }
}

fn delete_selected_entry() {
    lt sel = rt::tree_selected_data(g_tree)
    if sel == "" || sel == g_project_dir { ret }
    lt answer = rt::message_confirm("Supprimer", "Supprimer définitivement « " + rt::path_name(sel) + " » ?")
    if answer != 1 { ret }
    if (rt::delete_path(sel)) {
        refresh_project()
        set_status("Supprimé : " + sel)
    } else {
        set_status("Échec de la suppression")
    }
}

fn on_tree_double_click() {
    lt sel = rt::tree_selected_data(g_tree)
    if sel == "" { ret }
    if !(rt::is_dir(sel)) {
        open_file_path(sel)
    }
}

fn on_outline_activated() {
    lt raw_line = rt::list_selected_data(g_outline_list)
    if raw_line == "" { ret }
    lt ed = current_editor()
    if ed == 0 { ret }
    rt::editor_goto_line(ed, atoi(raw_line))
    refresh_cursor_status()
}

fn on_problem_activated() {
    lt raw_line = rt::list_selected_data(g_problems_list)
    if raw_line == "" { ret }
    lt ed = current_editor()
    if ed == 0 { ret }
    rt::editor_goto_line(ed, atoi(raw_line))
    refresh_cursor_status()
}

fn on_path_bar_return() {
    lt p = gs_string_trim(rt::line_edit_text(g_path_bar))
    if p != "" && (os::exists(p)) && !(rt::is_dir(p)) {
        open_file_path(p)
    }
}

fn toggle_find_bar() {
    g_find_visible = !g_find_visible
    rt::set_visible(g_find_bar, g_find_visible)
    if g_find_visible {
        rt::set_focus(g_find_input)
    }
}

fn hide_find_bar() {
    g_find_visible = false
    rt::set_visible(g_find_bar, false)
    lt ed = current_editor()
    if ed != 0 { rt::set_focus(ed) }
}

fn find_next_action() {
    lt ed = current_editor()
    if ed == 0 { ret }
    lt query = rt::line_edit_text(g_find_input)
    if query == "" { ret }
    lt case_sens = rt::is_checked(g_find_case_cb)
    if (rt::editor_find_next(ed, query, case_sens)) {
        set_status("Occurrence trouvée : " + query)
    } else {
        set_status("Aucune occurrence pour : " + query)
    }
}

fn replace_one_action() {
    lt ed = current_editor()
    if ed == 0 { ret }
    lt query = rt::line_edit_text(g_find_input)
    lt repl = rt::line_edit_text(g_replace_input)
    if query == "" { ret }
    lt case_sens = rt::is_checked(g_find_case_cb)
    lt replaced = rt::editor_replace(ed, query, repl, case_sens)
    if replaced > 0 {
        set_status("Occurrence remplacée")
    } else {
        set_status("Aucune occurrence à remplacer")
    }
}

fn replace_all_action() {
    lt ed = current_editor()
    if ed == 0 { ret }
    lt query = rt::line_edit_text(g_find_input)
    lt repl = rt::line_edit_text(g_replace_input)
    if query == "" { ret }
    lt case_sens = rt::is_checked(g_find_case_cb)
    lt count = rt::editor_replace_all(ed, query, repl, case_sens)
    set_status(count + " remplacement(s) effectué(s)")
}

fn goto_line_action() {
    lt ed = current_editor()
    if ed == 0 { ret }
    lt raw = rt::prompt_text("Aller à la ligne", "Numéro de ligne :", "" + rt::editor_cursor_line(ed))
    if raw == "" { ret }
    lt ln = atoi(raw)
    if ln > 0 {
        rt::editor_goto_line(ed, ln)
        refresh_cursor_status()
        set_status("Ligne " + ln)
    }
}

fn toggle_sidebar() {
    g_sidebar_visible = !g_sidebar_visible
    rt::set_visible(g_sidebar_panel, g_sidebar_visible)
}

fn toggle_bottom_panel() {
    g_bottom_visible = !g_bottom_visible
    rt::set_visible(g_bottom_panel, g_bottom_visible)
}

fn zoom_in_editor() {
    lt ed = current_editor()
    if ed == 0 { ret }
    rt::editor_set_font_size(ed, rt::editor_font_size(ed) + 1)
    refresh_cursor_status()
}

fn zoom_out_editor() {
    lt ed = current_editor()
    if ed == 0 { ret }
    rt::editor_set_font_size(ed, rt::editor_font_size(ed) - 1)
    refresh_cursor_status()
}

fn insert_template_action() {
    lt choice = rt::combobox_current_index(g_template_combo)
    muts kind = "script"
    if choice == 1 { kind = "rt_app" }
    if choice == 2 { kind = "class_module" }
    open_new_tab("", meta::starter_template(kind), "")
    set_status("Modèle GoScript ouvert dans un nouvel onglet")
}

fn build_application_action() {
    lt idx = current_tab_index()
    if idx < 0 { ret }
    lt entry = g_tab_paths[idx]
    if entry == "" || entry == 0 {
        rt::message_info("Créer une application", "Enregistre d'abord le fichier d'entrée dans le dossier du projet.")
        ret
    }
    lt suggested = rt::path_name(g_project_dir)
    if suggested == "" { suggested = "goscript-app" }
    lt app_name = rt::prompt_text("Créer une application Linux", "Nom du paquet (minuscules, chiffres et tirets) :", suggested)
    if app_name == "" { ret }
    lt version = rt::prompt_text("Version de l'application", "Version :", "1.0.0")
    if version == "" { ret }
    lt output = rt::save_file_dialog("Créer le paquet Linux autonome", "Paquet Debian (*.deb)")
    if output == "" { ret }
    set_status("Construction du paquet autonome…")
    if (build::debian_app(g_project_dir, entry, app_name, version, output)) {
        set_status("Paquet créé : " + output)
        rt::message_info("Application prête", "Le paquet contient le runtime GoScript. Il peut être installé sur Linux sans installer GoScript séparément.\n\n" + output)
    } else {
        set_status("Échec de création du paquet")
        rt::message_info("Création impossible", "Vérifie le nom, le numéro de version, l'entrée du projet et la présence de dpkg-deb.\nLa cible Linux .deb fonctionne sur cette plateforme.")
    }
}

fn compile_native_action() {
    lt idx = current_tab_index()
    if idx < 0 { ret }
    lt source = g_tab_paths[idx]
    if source == "" || source == 0 {
        rt::message_info("Compiler natif", "Enregistre d'abord le fichier d'entrée.")
        ret
    }
    lt output = rt::save_file_dialog("Compiler vers un exécutable machine", "Exécutable natif (*)")
    if output == "" { ret }
    set_status("Compilation Goscript vers le code machine…")
    if (compiler::compile_native(source, output)) {
        set_status("Exécutable natif créé : " + output)
        rt::message_info("Compilation terminée", "Le fichier créé est un exécutable machine autonome pour ce système.\n\n" + output)
    } else {
        set_status("Échec de compilation native")
        rt::message_info("Compilation native", "La compilation native demande un compilateur C cc sur cet ordinateur. Le sous-ensemble actuel prend en charge les fonctions et valeurs int/bool, variables locales, calculs entiers, conditions, boucles while, ret, print et println. Les imports, chaînes en variables, structures et fonctions du runtime ne sont pas encore pris en charge. Consulte le terminal pour le détail de l'erreur.")
    }
}

fn apply_theme(index: int) {
    g_current_theme = index
    muts bg = "#151618"
    muts panel = "#0d0d0e"
    muts raised = "#3b3a3a"
    muts editor_bg = "#1c1d1f"
    muts text = "#ffffff"
    muts muted = "#69758d"
    muts border = "#070707"
    muts accent = "#7068ed"
    muts accent_hover = "#938cff"
    muts selection = "#121213"

    if index == 1 {
        bg = "#181b25"
        panel = "#222634"
        raised = "#2d3243"
        editor_bg = "#151822"
        text = "#f0f1f8"
        muted = "#a8aec2"
        border = "#393f53"
        accent = "#9a91ff"
        accent_hover = "#bbb5ff"
        selection = "#403b68"
    }
    if index == 2 {
        bg = "#071411"
        panel = "#0c1d19"
        raised = "#142a24"
        editor_bg = "#050d0b"
        text = "#ffffff"
        muted = "#a4c7bc"
        border = "#21483d"
        accent = "#45d6b0"
        accent_hover = "#74edcb"
        selection = "#164a3b"
    }
    if index == 3 {
        bg = "#000000"
        panel = "#080d12"
        raised = "#111b24"
        editor_bg = "#000000"
        text = "#ffffff"
        muted = "#a6bac8"
        border = "#193344"
        accent = "#58c8ff"
        accent_hover = "#8cddff"
        selection = "#123044"
    }

    g_theme_apply_ok = rt::set_application_gcss(
        "QWidget { background-color: " + bg + "; color: " + text + "; font-family: Inter, 'SF Pro Display', sans-serif; font-size: 13px; }" +
        "QWidget#toolbar { background-color: " + panel + "; border: 1px solid " + border + "; border-radius: 18px; }" +
        "QWidget#findbar { background-color: " + panel + "; border: 1px solid " + accent + "; border-radius: 14px; }" +
        "QWidget#statusbar { background-color: " + panel + "; border: 1px solid " + border + "; border-radius: 12px; }" +
        "QPushButton { background-color: " + raised + "; color: " + text + "; border: 1px solid " + border + "; padding: 8px 13px; border-radius: 11px; font-weight: 600; }" +
        "QPushButton:hover { background-color: " + panel + "; border-color: " + accent + "; color: " + accent + "; }" +
        "QPushButton:pressed { background-color: " + selection + "; }" +
        "button.primary { background-color: " + accent + "; color: #ffffff; border: 1px solid " + accent_hover + "; font-weight: bold; }" +
        "button.primary:hover { background-color: " + accent_hover + "; color: #ffffff; }" +
        "button.secondary { background-color: " + panel + "; color: " + accent + "; border: 1px solid " + border + "; padding: 6px 8px; }" +
        "button.danger { background-color: " + panel + "; color: #dd596c; border: 1px solid #edc7cd; }" +
        "QLineEdit, QComboBox { background-color: " + editor_bg + "; color: " + text + "; border: 1px solid " + border + "; padding: 9px 12px; border-radius: 11px; selection-background-color: " + selection + "; }" +
        "QLineEdit:focus, QComboBox:focus { border: 1px solid " + accent + "; background-color: " + panel + "; }" +
        "QComboBox::drop-down { border: 0; width: 24px; }" +
        "QComboBox QAbstractItemView { background-color: " + panel + "; color: " + text + "; border: 1px solid " + border + "; selection-background-color: " + selection + "; padding: 5px; }" +
        "QPlainTextEdit { background-color: " + editor_bg + "; color: " + text + "; border: 1px solid " + border + "; selection-background-color: " + selection + "; border-radius: 12px; padding: 6px; }" +
        "QPlainTextEdit#goscript-editor { background-color: " + editor_bg + "; border: 0; border-radius: 0; padding: 14px 16px; selection-background-color: " + selection + "; }" +
        "QTreeWidget, QListWidget { background-color: " + panel + "; color: " + text + "; border: 1px solid " + border + "; border-radius: 13px; outline: 0; padding: 6px; }" +
        "QTreeWidget::item, QListWidget::item { padding: 7px 8px; border-radius: 8px; }" +
        "QTreeWidget::item:selected, QListWidget::item:selected { background-color: " + selection + "; color: " + text + "; border-radius: 8px; }" +
        "QTreeWidget::item:hover, QListWidget::item:hover { background-color: " + raised + "; border-radius: 8px; }" +
        "QTabWidget::pane { border: 1px solid " + border + "; background-color: " + panel + "; border-radius: 13px; }" +
        "QTabBar::tab { background-color: " + bg + "; color: " + muted + "; padding: 9px 15px; border: 1px solid " + border + "; border-bottom: none; margin-right: 4px; border-top-left-radius: 10px; border-top-right-radius: 10px; }" +
        "QTabBar::tab:selected { background-color: " + panel + "; color: " + text + "; border-top: 2px solid " + accent + "; }" +
        "QTabBar::tab:hover { color: " + accent_hover + "; }" +
        "QMenu { background-color: " + panel + "; color: " + text + "; border: 1px solid " + border + "; border-radius: 12px; padding: 6px; }" +
        "QMenu::item { padding: 8px 28px 8px 12px; border-radius: 7px; }" +
        "QMenu::item:selected { background-color: " + selection + "; color: " + text + "; }" +
        "QMenu::separator { height: 1px; background-color: " + border + "; margin: 6px 8px; }" +
        "QToolTip { background-color: " + panel + "; color: " + text + "; border: 1px solid " + accent + "; border-radius: 9px; padding: 8px 10px; }" +
        "QScrollBar:vertical { background-color: " + editor_bg + "; width: 10px; margin: 3px; border-radius: 5px; }" +
        "QScrollBar::handle:vertical { background-color: " + border + "; min-height: 30px; border-radius: 5px; }" +
        "QScrollBar::handle:vertical:hover { background-color: " + accent + "; }" +
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }" +
        "QScrollBar:horizontal { background-color: " + editor_bg + "; height: 10px; margin: 3px; border-radius: 5px; }" +
        "QScrollBar::handle:horizontal { background-color: " + border + "; min-width: 30px; border-radius: 5px; }" +
        "QScrollBar::handle:horizontal:hover { background-color: " + accent + "; }" +
        "QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }" +
        "QCheckBox { spacing: 7px; color: " + muted + "; }" +
        "QCheckBox::indicator { width: 16px; height: 16px; border: 1px solid " + border + "; border-radius: 4px; background-color: " + editor_bg + "; }" +
        "QCheckBox::indicator:checked { background-color: " + accent + "; border-color: " + accent + "; }" +
        "QSplitter::handle { background-color: " + bg + "; border-radius: 2px; }" +
        "QSplitter::handle:hover { background-color: " + accent + "; }" +
        "QLabel { color: " + muted + "; }" +
        "label.logo-mark { color: #ffffff; background-color: " + accent + "; border: 1px solid " + accent_hover + "; border-radius: 13px; font-size: 23px; font-weight: bold; min-width: 40px; max-width: 40px; min-height: 38px; max-height: 38px; qproperty-alignment: AlignCenter; }" +
        "label.brand { color: " + text + "; font-weight: bold; font-size: 18px; padding: 0 4px; }" +
        "label.brand-subtitle { color: " + muted + "; font-size: 10px; letter-spacing: 1px; }" +
        "label.section { color: " + accent + "; font-weight: bold; font-size: 11px; letter-spacing: 0.7px; }")
}

fn on_theme_changed() {
    apply_theme(rt::combobox_current_index(g_theme_combo))
    if g_current_theme == 0 { set_status("Thème appliqué : Liquid Glass") }
    if g_current_theme == 1 { set_status("Thème appliqué : Graphite") }
    if g_current_theme == 2 { set_status("Thème appliqué : Menthe") }
    if g_current_theme == 3 { set_status("Thème appliqué : Noir OLED") }
}

fn open_vscode_marketplace() {
    lt query = gs_string_trim(rt::line_edit_text(g_extension_id))
    if query == "" { query = "goscript" }
    // The Marketplace remains the source of truth; open its live search page.
    rt::terminal_send(g_terminal, "xdg-open 'https://marketplace.visualstudio.com/search?term=" + query + "&target=VSCode&category=All%20categories&sortBy=Relevance'\n")
    set_status("Recherche VS Code Marketplace : " + query)
}

fn install_vscode_extension() {
    lt extension_id = gs_string_trim(rt::line_edit_text(g_extension_id))
    if extension_id == "" {
        rt::message_info("Extensions VS Code", "Saisis l'identifiant éditeur.extension, par exemple golang.Go.")
        ret
    }
    for ch in extension_id {
        lt allowed = (ch >= "a" && ch <= "z") || (ch >= "A" && ch <= "Z") ||
                     (ch >= "0" && ch <= "9") || ch == "." || ch == "-" || ch == "_"
        if !allowed {
            rt::message_info("Identifiant invalide", "Utilise uniquement lettres, chiffres, points, tirets et underscores.")
            ret
        }
    }
    rt::terminal_send(g_terminal, "code --install-extension '" + extension_id + "'\n")
    set_status("Installation demandée pour " + extension_id + " via VS Code CLI")
}

fn connect_vscode() {
    rt::terminal_send(g_terminal, "code .\n")
    set_status("Ouverture du projet dans VS Code")
}
fn connect_pycharm() {
    rt::terminal_send(g_terminal, "pycharm .\n")
    set_status("Ouverture du projet dans PyCharm")
}
fn connect_intellij() {
    rt::terminal_send(g_terminal, "idea .\n")
    set_status("Ouverture du projet dans IntelliJ IDEA")
}

fn make_window() {
    rt::application()
    g_window = rt::window("GS Desktop — IDE GoScript", 1400, 900)
    muts icon_path = g_project_dir + "/apps/gs-desktop/assets/goscript-g.svg"
    if !(os::exists(icon_path)) {
        icon_path = g_project_dir + "/assets/goscript-g.svg"
    }
    if (os::exists(icon_path)) {
        rt::set_window_icon(g_window, icon_path)
    }

    lt root = rt::vbox()
    rt::set_margins(root, 8, 8, 8, 8)
    rt::set_spacing(root, 6)

    // ─── Barre d'outils supérieure ───
    lt toolbar_panel = rt::widget()
    rt::set_name(toolbar_panel, "toolbar")
    lt toolbar_stack = rt::vbox()
    rt::set_margins(toolbar_stack, 8, 7, 8, 7)
    rt::set_spacing(toolbar_stack, 6)
    lt toolbar_row = rt::widget()
    lt toolbar = rt::hbox()
    rt::set_margins(toolbar, 0, 0, 0, 0)
    rt::set_spacing(toolbar, 7)
    rt::set_layout(toolbar_row, toolbar)
    lt command_row_panel = rt::widget()
    lt command_row = rt::hbox()
    rt::set_margins(command_row, 0, 0, 0, 0)
    rt::set_spacing(command_row, 6)
    rt::set_layout(command_row_panel, command_row)
    rt::set_layout(toolbar_panel, toolbar_stack)
    rt::add(toolbar_stack, toolbar_row)
    rt::add(toolbar_stack, command_row_panel)

    lt logo_mark = rt::label("G")
    rt::set_class(logo_mark, "logo-mark")
    lt brand = rt::label("GoScript")
    rt::set_class(brand, "brand")
    lt brand_subtitle = rt::label("DESKTOP IDE")
    rt::set_class(brand_subtitle, "brand-subtitle")
    rt::add(toolbar, logo_mark)
    rt::add(toolbar, brand)
    rt::add(toolbar, brand_subtitle)
    lt new_btn = rt::button("Nouveau")
    lt open_btn = rt::button("Ouvrir")
    lt save_btn = rt::button("Enregistrer")
    lt save_as_btn = rt::button("Enr. sous")
    lt find_btn = rt::button("Rechercher")
    lt goto_btn = rt::button("Ligne...")
    lt check_btn = rt::button("Vérifier")
    rt::set_class(check_btn, "secondary")
    lt run_btn = rt::button("▶ Exécuter")
    rt::set_class(run_btn, "primary")
    lt stop_btn = rt::button("■ Stop")
    rt::set_class(stop_btn, "danger")

    g_theme_combo = rt::combobox()
    rt::add_item(g_theme_combo, "Thème · Liquid Glass")
    rt::add_item(g_theme_combo, "Thème · Graphite")
    rt::add_item(g_theme_combo, "Thème · Menthe")
    rt::add_item(g_theme_combo, "Thème · Noir + néo bleu")
    rt::set_tooltip(g_theme_combo, "Choisir l'apparence de GS Desktop")

    g_template_combo = rt::combobox()
    rt::add_item(g_template_combo, "Modèle : Script")
    rt::add_item(g_template_combo, "Modèle : App Rt Qt6")
    rt::add_item(g_template_combo, "Modèle : Classe / Module")
    lt template_btn = rt::button("+ Modèle")

    lt toggle_side_btn = rt::button("Explorateur")
    lt toggle_term_btn = rt::button("Terminal")
    lt build_app_btn = rt::button("Créer l'application")
    rt::set_class(build_app_btn, "primary")
    lt native_build_btn = rt::button("Compiler natif")
    rt::set_class(native_build_btn, "secondary")
    rt::set_tooltip(native_build_btn, "Transformer le sous-ensemble compilable Goscript en code machine (exécutable autonome)")

    rt::set_tooltip(new_btn, "Nouveau fichier (Ctrl+N)")
    rt::set_tooltip(open_btn, "Ouvrir un fichier (Ctrl+O)")
    rt::set_tooltip(save_btn, "Enregistrer (Ctrl+S)")
    rt::set_tooltip(save_as_btn, "Enregistrer sous (Ctrl+Shift+S)")
    rt::set_tooltip(find_btn, "Rechercher et remplacer (Ctrl+F)")
    rt::set_tooltip(goto_btn, "Aller à la ligne (Ctrl+G)")
    rt::set_tooltip(check_btn, "Vérifier la syntaxe avec gd --check (F6)")
    rt::set_tooltip(run_btn, "Enregistrer et exécuter avec gd (F5)")
    rt::set_tooltip(stop_btn, "Interrompre le processus dans le terminal")

    rt::add(toolbar, new_btn)
    rt::add(toolbar, open_btn)
    rt::add(toolbar, save_btn)
    rt::add(toolbar, run_btn)
    rt::add(toolbar, g_theme_combo)

    rt::add(command_row, save_as_btn)
    rt::add(command_row, find_btn)
    rt::add(command_row, goto_btn)
    rt::add(command_row, check_btn)
    rt::add(command_row, stop_btn)
    rt::add(command_row, g_template_combo)
    rt::add(command_row, template_btn)
    rt::add(command_row, build_app_btn)
    rt::add(command_row, native_build_btn)
    rt::add(command_row, toggle_side_btn)
    rt::add(command_row, toggle_term_btn)

    // IDE links and VS Code Marketplace access
    lt ide_row_panel = rt::widget()
    lt ide_row = rt::hbox()
    rt::set_spacing(ide_row, 6)
    rt::set_layout(ide_row_panel, ide_row)
    lt vscode_btn = rt::button("VS Code")
    lt pycharm_btn = rt::button("PyCharm")
    lt idea_btn = rt::button("IntelliJ")
    g_extension_id = rt::line_edit("")
    rt::set_line_edit_placeholder(g_extension_id, "Extension VS Code · éditeur.extension")
    lt marketplace_btn = rt::button("Marketplace")
    lt install_extension_btn = rt::button("Installer")
    rt::set_class(marketplace_btn, "secondary")
    rt::set_class(install_extension_btn, "secondary")
    rt::add(ide_row, vscode_btn)
    rt::add(ide_row, pycharm_btn)
    rt::add(ide_row, idea_btn)
    rt::add(ide_row, g_extension_id)
    rt::add(ide_row, marketplace_btn)
    rt::add(ide_row, install_extension_btn)
    rt::on_click(vscode_btn, connect_vscode)
    rt::on_click(pycharm_btn, connect_pycharm)
    rt::on_click(idea_btn, connect_intellij)
    rt::on_click(marketplace_btn, open_vscode_marketplace)
    rt::on_click(install_extension_btn, install_vscode_extension)

    // ─── Panneau latéral gauche (Explorateur + Plan) ───
    g_sidebar_panel = rt::widget()
    lt sidebar_layout = rt::vbox()
    rt::set_margins(sidebar_layout, 0, 0, 0, 0)
    rt::set_spacing(sidebar_layout, 4)
    rt::set_layout(g_sidebar_panel, sidebar_layout)
    rt::set_min_size(g_sidebar_panel, 270, 400)

    g_sidebar_splitter = rt::splitter(false)

    lt explorer_box = rt::widget()
    lt explorer_layout = rt::vbox()
    rt::set_margins(explorer_layout, 4, 4, 4, 4)
    rt::set_spacing(explorer_layout, 4)
    rt::set_layout(explorer_box, explorer_layout)

    lt explorer_header = rt::label("EXPLORATEUR DE PROJET")
    rt::set_class(explorer_header, "section")
    lt proj_btns = rt::widget()
    lt proj_btns_layout = rt::hbox()
    rt::set_margins(proj_btns_layout, 0, 0, 0, 0)
    rt::set_spacing(proj_btns_layout, 4)
    rt::set_layout(proj_btns, proj_btns_layout)
    lt proj_open_btn = rt::button("Projet...")
    rt::set_class(proj_open_btn, "secondary")
    rt::set_tooltip(proj_open_btn, "Choisir un dossier de projet à ouvrir")
    lt proj_refresh_btn = rt::button("↻")
    rt::set_class(proj_refresh_btn, "secondary")
    lt new_file_btn = rt::button("+ Fichier")
    rt::set_class(new_file_btn, "secondary")
    lt new_dir_btn = rt::button("+ Dossier")
    rt::set_class(new_dir_btn, "secondary")
    rt::set_tooltip(proj_refresh_btn, "Actualiser l'arborescence")
    rt::add(proj_btns_layout, proj_open_btn)
    rt::add(proj_btns_layout, new_file_btn)
    rt::add(proj_btns_layout, new_dir_btn)
    rt::add(proj_btns_layout, proj_refresh_btn)

    lt proj_edit_btns = rt::widget()
    lt proj_edit_layout = rt::hbox()
    rt::set_margins(proj_edit_layout, 0, 0, 0, 0)
    rt::set_spacing(proj_edit_layout, 4)
    rt::set_layout(proj_edit_btns, proj_edit_layout)
    lt rename_btn = rt::button("Renommer")
    lt delete_btn = rt::button("Supprimer")
    rt::set_class(rename_btn, "secondary")
    rt::set_class(delete_btn, "secondary")
    lt enter_folder_btn = rt::button("Ouvrir")
    rt::set_class(enter_folder_btn, "secondary")
    rt::set_tooltip(enter_folder_btn, "Ouvrir le dossier sélectionné comme projet")
    rt::add(proj_edit_layout, enter_folder_btn)
    rt::add(proj_edit_layout, rename_btn)
    rt::add(proj_edit_layout, delete_btn)

    g_filter_input = rt::line_edit("")
    rt::set_line_edit_placeholder(g_filter_input, "Filtrer les fichiers...")
    g_tree = rt::tree_widget()

    rt::add(explorer_layout, explorer_header)
    rt::add(explorer_layout, proj_btns)
    rt::add(explorer_layout, proj_edit_btns)
    rt::add(explorer_layout, g_filter_input)
    rt::add(explorer_layout, g_tree)

    lt outline_box = rt::widget()
    lt outline_layout = rt::vbox()
    rt::set_margins(outline_layout, 4, 4, 4, 4)
    rt::set_spacing(outline_layout, 4)
    rt::set_layout(outline_box, outline_layout)
    lt outline_header = rt::label("PLAN DU FICHIER (SYMBOLES)")
    rt::set_class(outline_header, "section")
    g_outline_list = rt::list_widget()
    rt::add(outline_layout, outline_header)
    rt::add(outline_layout, g_outline_list)

    rt::splitter_add(g_sidebar_splitter, explorer_box)
    rt::splitter_add(g_sidebar_splitter, outline_box)
    rt::splitter_set_sizes(g_sidebar_splitter, 420, 220)
    rt::add(sidebar_layout, g_sidebar_splitter)

    // ─── Zone centrale : Éditeur multi-onglets + Recherche + Panneau bas ───
    lt center_panel = rt::widget()
    lt center_layout = rt::vbox()
    rt::set_margins(center_layout, 0, 0, 0, 0)
    rt::set_spacing(center_layout, 4)
    rt::set_layout(center_panel, center_layout)

    g_workspace_splitter = rt::splitter(false)

    lt editor_area = rt::widget()
    lt editor_area_layout = rt::vbox()
    rt::set_margins(editor_area_layout, 0, 0, 0, 0)
    rt::set_spacing(editor_area_layout, 4)
    rt::set_layout(editor_area, editor_area_layout)

    lt path_row = rt::widget()
    lt path_row_layout = rt::hbox()
    rt::set_margins(path_row_layout, 0, 0, 0, 0)
    rt::set_spacing(path_row_layout, 4)
    rt::set_layout(path_row, path_row_layout)
    g_path_bar = rt::line_edit("")
    rt::set_line_edit_placeholder(g_path_bar, "Chemin du fichier actif (Entrée pour ouvrir)...")
    lt zoom_out_btn = rt::button("A-")
    lt zoom_in_btn = rt::button("A+")
    lt close_tab_btn = rt::button("Fermer onglet")
    rt::add(path_row_layout, g_path_bar)
    rt::add(path_row_layout, zoom_out_btn)
    rt::add(path_row_layout, zoom_in_btn)
    rt::add(path_row_layout, close_tab_btn)

    g_find_bar = rt::widget()
    rt::set_name(g_find_bar, "findbar")
    lt find_layout = rt::hbox()
    rt::set_margins(find_layout, 4, 4, 4, 4)
    rt::set_spacing(find_layout, 4)
    rt::set_layout(g_find_bar, find_layout)
    g_find_input = rt::line_edit("")
    rt::set_line_edit_placeholder(g_find_input, "Rechercher...")
    g_replace_input = rt::line_edit("")
    rt::set_line_edit_placeholder(g_replace_input, "Remplacer par...")
    g_find_case_cb = rt::checkbox("Aa")
    lt find_next_btn = rt::button("Suivant")
    lt replace_one_btn = rt::button("Remplacer")
    lt replace_all_btn = rt::button("Tout")
    lt find_close_btn = rt::button("×")
    rt::add(find_layout, g_find_input)
    rt::add(find_layout, g_replace_input)
    rt::add(find_layout, g_find_case_cb)
    rt::add(find_layout, find_next_btn)
    rt::add(find_layout, replace_one_btn)
    rt::add(find_layout, replace_all_btn)
    rt::add(find_layout, find_close_btn)
    rt::set_visible(g_find_bar, false)

    g_tabs = rt::tab_widget()
    rt::tab_set_closable(g_tabs, true)

    rt::add(editor_area_layout, path_row)
    rt::add(editor_area_layout, g_find_bar)
    rt::add(editor_area_layout, g_tabs)

    // ─── Panneau bas : Terminal + Problèmes ───
    g_bottom_panel = rt::widget()
    lt bottom_layout = rt::vbox()
    rt::set_margins(bottom_layout, 0, 0, 0, 0)
    rt::set_spacing(bottom_layout, 4)
    rt::set_layout(g_bottom_panel, bottom_layout)
    rt::set_min_size(g_bottom_panel, 400, 170)

    lt term_tab_widget = rt::widget()
    lt term_tab_layout = rt::vbox()
    rt::set_margins(term_tab_layout, 4, 4, 4, 4)
    rt::set_spacing(term_tab_layout, 4)
    rt::set_layout(term_tab_widget, term_tab_layout)

    lt term_actions = rt::widget()
    lt term_actions_layout = rt::hbox()
    rt::set_margins(term_actions_layout, 0, 0, 0, 0)
    rt::set_spacing(term_actions_layout, 6)
    rt::set_layout(term_actions, term_actions_layout)
    lt clear_term_btn = rt::button("Effacer terminal")
    lt int_term_btn = rt::button("Interrompre (^C)")
    rt::add(term_actions_layout, rt::label("Shell GoScript intégré"))
    rt::add(term_actions_layout, clear_term_btn)
    rt::add(term_actions_layout, int_term_btn)

    g_terminal = rt::terminal()
    rt::add(term_tab_layout, term_actions)
    rt::add(term_tab_layout, g_terminal)

    g_problems_list = rt::list_widget()
    g_help_panel = rt::text_edit("AIDE GOSCRIPT\n\nPlace le curseur sur un mot-clé, un import ou une fonction pour voir son rôle.\n\nCtrl+Espace ouvre les suggestions.\nTab indente le code.\nEntrée aligne le bloc.")
    rt::set_text_edit_read_only(g_help_panel, true)

    g_bottom_tabs = rt::tab_widget()
    rt::tab_set_closable(g_bottom_tabs, false)
    rt::tab_add(g_bottom_tabs, term_tab_widget, "Terminal")
    rt::tab_add(g_bottom_tabs, g_problems_list, "Problèmes")
    rt::tab_add(g_bottom_tabs, g_help_panel, "Aide Goscript")
    rt::add(bottom_layout, g_bottom_tabs)

    rt::splitter_add(g_workspace_splitter, editor_area)
    rt::splitter_add(g_workspace_splitter, g_bottom_panel)
    rt::splitter_set_sizes(g_workspace_splitter, 540, 220)
    rt::splitter_set_stretch(g_workspace_splitter, 0, 3)
    rt::splitter_set_stretch(g_workspace_splitter, 1, 1)
    rt::add(center_layout, g_workspace_splitter)

    g_main_splitter = rt::splitter(true)
    rt::splitter_add(g_main_splitter, g_sidebar_panel)
    rt::splitter_add(g_main_splitter, center_panel)
    rt::splitter_set_sizes(g_main_splitter, 300, 1080)
    rt::splitter_set_stretch(g_main_splitter, 0, 0)
    rt::splitter_set_stretch(g_main_splitter, 1, 1)

    // ─── Barre de statut ───
    lt status_bar = rt::widget()
    rt::set_name(status_bar, "statusbar")
    lt status_layout = rt::hbox()
    rt::set_margins(status_layout, 6, 3, 6, 3)
    rt::set_spacing(status_layout, 14)
    rt::set_layout(status_bar, status_layout)

    g_status_left = rt::label("Prêt — projet : " + g_project_dir)
    g_status_syntax = rt::label("Syntaxe : OK")
    g_status_cursor = rt::label("Ln 1, Col 1")
    lt lang_badge = rt::label("GoScript (.gjs)  |  UTF-8")

    rt::add(status_layout, g_status_left)
    rt::add(status_layout, g_status_syntax)
    rt::add(status_layout, g_status_cursor)
    rt::add(status_layout, lang_badge)

    rt::add(root, toolbar_panel)
    rt::add(root, ide_row_panel)
    rt::add(root, g_main_splitter)
    rt::add(root, status_bar)
    rt::set_layout(g_window, root)

    // ─── Connexions signaux ───
    rt::on_click(new_btn, new_source)
    rt::on_click(open_btn, open_source)
    rt::on_click(save_btn, save_source)
    rt::on_click(save_as_btn, save_source_as)
    rt::on_click(find_btn, toggle_find_bar)
    rt::on_click(goto_btn, goto_line_action)
    rt::on_click(check_btn, check_syntax_action)
    rt::on_click(run_btn, run_source)
    rt::on_click(stop_btn, stop_terminal)
    rt::on_click(template_btn, insert_template_action)
    rt::on_click(build_app_btn, build_application_action)
    rt::on_click(native_build_btn, compile_native_action)
    rt::on_click(toggle_side_btn, toggle_sidebar)
    rt::on_click(toggle_term_btn, toggle_bottom_panel)
    rt::combobox_on_changed(g_theme_combo, on_theme_changed)

    rt::on_click(proj_open_btn, choose_project)
    rt::on_click(proj_refresh_btn, refresh_project)
    rt::on_click(new_file_btn, create_new_file_in_project)
    rt::on_click(new_dir_btn, create_new_dir_in_project)
    rt::on_click(rename_btn, rename_selected_entry)
    rt::on_click(delete_btn, delete_selected_entry)
    rt::on_click(enter_folder_btn, open_selected_folder)

    rt::on_click(zoom_in_btn, zoom_in_editor)
    rt::on_click(zoom_out_btn, zoom_out_editor)
    rt::on_click(close_tab_btn, close_current_tab)

    rt::on_click(find_next_btn, find_next_action)
    rt::on_click(replace_one_btn, replace_one_action)
    rt::on_click(replace_all_btn, replace_all_action)
    rt::on_click(find_close_btn, hide_find_bar)
    rt::line_edit_on_return(g_find_input, find_next_action)
    rt::line_edit_on_return(g_path_bar, on_path_bar_return)
    rt::line_edit_on_changed(g_filter_input, refresh_project)

    rt::on_click(clear_term_btn, clear_terminal)
    rt::on_click(int_term_btn, stop_terminal)

    rt::tree_on_item_double_clicked(g_tree, on_tree_double_click)
    rt::list_on_item_clicked(g_outline_list, on_outline_activated)
    rt::list_on_item_activated(g_outline_list, on_outline_activated)
    rt::list_on_item_clicked(g_problems_list, on_problem_activated)
    rt::list_on_item_activated(g_problems_list, on_problem_activated)
    rt::tab_on_changed(g_tabs, on_tab_changed)
    rt::tab_on_close_requested(g_tabs, on_tab_close_requested)

    // ─── Raccourcis clavier ───
    rt::shortcut(g_window, "Ctrl+N", new_source)
    rt::shortcut(g_window, "Ctrl+O", open_source)
    rt::shortcut(g_window, "Ctrl+S", save_source)
    rt::shortcut(g_window, "Ctrl+Shift+S", save_source_as)
    rt::shortcut(g_window, "Ctrl+W", close_current_tab)
    rt::shortcut(g_window, "F5", run_source)
    rt::shortcut(g_window, "Ctrl+R", run_source)
    rt::shortcut(g_window, "F6", check_syntax_action)
    rt::shortcut(g_window, "Ctrl+F", toggle_find_bar)
    rt::shortcut(g_window, "Ctrl+G", goto_line_action)
    rt::shortcut(g_window, "Ctrl+B", toggle_sidebar)
    rt::shortcut(g_window, "Ctrl+J", toggle_bottom_panel)
    rt::shortcut(g_window, "Ctrl+=", zoom_in_editor)
    rt::shortcut(g_window, "Ctrl+-", zoom_out_editor)

    rt::combobox_set_current_index(g_theme_combo, 3)
    apply_theme(3)

    refresh_project()
    open_new_tab("", meta::starter_template("script"), "bienvenue.gjs")
    rt::show(g_window)
}

fn run_ide_self_test(): bool {
    rt::combobox_set_current_index(g_theme_combo, 1)
    rt::process_events()
    if g_theme_apply_ok != 1 || g_current_theme != 1 {
        println("FAIL: sélection du thème Graphite")
        ret false
    }
    rt::combobox_set_current_index(g_theme_combo, 2)
    rt::process_events()
    if g_theme_apply_ok != 1 || g_current_theme != 2 {
        println("FAIL: sélection du thème Menthe")
        ret false
    }
    rt::combobox_set_current_index(g_theme_combo, 3)
    rt::process_events()
    if g_theme_apply_ok != 1 || g_current_theme != 3 {
        println("FAIL: sélection du thème Noir OLED")
        ret false
    }
    rt::combobox_set_current_index(g_theme_combo, 0)
    rt::process_events()
    if g_theme_apply_ok != 1 || g_current_theme != 0 {
        println("FAIL: retour au thème Liquid Glass")
        ret false
    }

    apply_theme(0)
    if g_theme_apply_ok != 1 {
        println("FAIL: thème Liquid Glass invalide")
        ret false
    }
    apply_theme(1)
    if g_theme_apply_ok != 1 {
        println("FAIL: thème Graphite invalide")
        ret false
    }
    apply_theme(2)
    if g_theme_apply_ok != 1 {
        println("FAIL: thème Menthe invalide")
        ret false
    }
    apply_theme(0)

    lt tree_test_root = temp_check_path() + ".tree-test"
    if (os::exists(tree_test_root)) {
        println("FAIL: temporary tree-test directory already exists")
        ret false
    }
    if !(rt::create_dir(tree_test_root + "/niveau1/niveau2")) {
        println("FAIL: cannot create nested tree-test directories")
        ret false
    }
    if !(io::write_file(tree_test_root + "/niveau1/niveau2/profond.gjs", "println(\"ok\")\n")) {
        rt::delete_path(tree_test_root)
        println("FAIL: cannot create nested tree-test file")
        ret false
    }
    lt previous_project = g_project_dir
    lt previous_filter = rt::line_edit_text(g_filter_input)
    rt::set_line_edit_text(g_filter_input, "")
    open_project(tree_test_root)
    if g_tree_count != 4 {
        open_project(previous_project)
        rt::set_line_edit_text(g_filter_input, previous_filter)
        rt::delete_path(tree_test_root)
        println("FAIL: nested project tree was not fully populated")
        ret false
    }
    rt::set_line_edit_text(g_filter_input, "profond.gjs")
    refresh_project()
    if g_tree_count != 4 {
        open_project(previous_project)
        rt::set_line_edit_text(g_filter_input, previous_filter)
        rt::delete_path(tree_test_root)
        println("FAIL: nested file filtering lost its folder hierarchy")
        ret false
    }
    open_project(previous_project)
    rt::set_line_edit_text(g_filter_input, previous_filter)
    rt::delete_path(tree_test_root)

    lt ed0 = current_editor()
    if ed0 == 0 {
        println("FAIL: no active editor")
        ret false
    }

    // 1. Test multi-tab + syntax check on valid file
    lt test_file = temp_check_path()
    lt valid_src = "fn carre(n: int): int {\n    ret n * n\n}\nprintln(str(carre(7)))\n"
    io::write_file(test_file, valid_src)
    open_file_path(test_file)
    rt::process_events()

    if rt::tab_count(g_tabs) < 2 {
        println("FAIL: multi-tab open did not create tab")
        os::remove(test_file)
        ret false
    }
    if !(run_syntax_check()) {
        println("FAIL: valid file failed syntax check")
        os::remove(test_file)
        ret false
    }

    // 2. Test symbol outline & cursor goto
    lt ed1 = current_editor()
    rt::editor_goto_line(ed1, 3)
    if rt::editor_cursor_line(ed1) != 3 {
        println("FAIL: editor_goto_line did not move cursor")
        os::remove(test_file)
        ret false
    }

    // 3. Test find & replace
    lt found = rt::editor_find_next(ed1, "carre", true)
    lt replaced = rt::editor_replace_all(ed1, "carre", "square", true)
    if !found || replaced != 2 {
        println("FAIL: find/replace failed: found=" + found + " replaced=" + replaced)
        os::remove(test_file)
        ret false
    }

    // 4. Test syntax diagnostics on broken code
    rt::set_text_edit_text(ed1, "fn broken(\n")
    lt bad_ok = run_syntax_check()
    if bad_ok {
        println("FAIL: broken code unexpectedly passed syntax check")
        os::remove(test_file)
        ret false
    }

    // 5. Clean close tab (discard dirty state cleanly)
    lt idx = current_tab_index()
    g_tab_dirty[idx] = false
    close_tab_at(idx)
    os::remove(test_file)
    ret true
}

make_window()
if os::getenv("GS_DESKTOP_TEST") == "1" {
    if (run_ide_self_test()) {
        print("OK GS Desktop UI initialized and verified")
    } else {
        print("FAIL GS Desktop self-test")
    }
    rt::destroy(g_window)
} else {
    rt::exec()
}
