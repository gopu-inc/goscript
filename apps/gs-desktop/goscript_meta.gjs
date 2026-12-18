golem goscript_meta

pub fn base_completions(): string {
    ret "async\nawait\nbreak\ncatch\nclass\ncn\ncontinue\ndict\nelse\nenm\nexcept\nexport\nextends\nfalse\nfinally\nfn\nfor\nfrom\ngolem\nif\nimpl\nimport\nin\njmp\nlambda\nlet\nloop\nlt\nmap\nmatch\nmuts\nnew\nnil\nnnl\nonly\npacket\npub\nraise\nret\nreturn\nsandbox\nsecurity\nsh\nspawn\nstruct\nswitch\nsysf\nthrow\ntimeout\ntrue\ntry\ntype\nunsafe\nuse\nwith\n" +
        "int\nfloat\ndouble\nstring\nbool\nvoid\nany\narray\n" +
        "print\nprintln\nlen\nstr\natoi\ntype_of\ntypeod\ninputln\nexit\nopen\nARGV\n" +
        "b64\nconfig\ncrypto\ndb\nerror\nfmt\nfs\ngcsv\ngsql\nhttp\nhttplib\nio\njson\nmath\nnet\nnn\nopenv\nos\nrandom\nrt\ns256\nshttp\nsqlite\nstd\nstrean\nstrings\ntar\ntensor\ntime\ntui\nui\nurllib\nxzip\n" +
        "rt::application\nrt::exec\nrt::quit\nrt::window\nrt::widget\nrt::label\nrt::button\nrt::line_edit\nrt::text_edit\nrt::code_editor\nrt::terminal\nrt::vbox\nrt::hbox\nrt::grid\nrt::splitter\nrt::tab_widget\nrt::tree_widget\nrt::list_widget\nrt::set_layout\nrt::add\nrt::show\nrt::on_click\nrt::set_application_gcss\n" +
        "io::read_file\nio::write_file\nio::append_file\n" +
        "os::getcwd\nos::list_dir\nos::exists\nos::getenv\nos::mkdir\nos::remove\n" +
        "fs::read\nfs::write\nfs::exists\nfs::mkdir\nfs::remove\nfs::size\n"
}

fn extract_ident_prefix(raw: string): string {
    muts out = ""
    for ch in raw {
        lt is_alnum = (ch >= "a" && ch <= "z") || (ch >= "A" && ch <= "Z") ||
                      (ch >= "0" && ch <= "9") || ch == "_"
        if is_alnum {
            out = out + ch
        } else {
            break
        }
    }
    ret out
}

fn strip_prefix_word(line_str: string, prefix: string): string {
    if gs_string_starts(line_str, prefix) == 0 {
        ret ""
    }
    lt parts = line_str.split_once(prefix)
    ret gs_string_trim(parts[1])
}

pub fn extract_outline(source: string): string {
    muts result = ""
    muts rem = source
    muts line_no = 1
    muts done = false
    muts in_block_comment = false

    while !done {
        lt has_nl = rem.contains("\n")
        muts line_text = rem
        if has_nl {
            lt parts = rem.split_once("\n")
            line_text = parts[0]
            rem = parts[1]
        } else {
            done = true
        }

        muts trimmed = gs_string_trim(line_text)
        if in_block_comment {
            if (trimmed.contains("*/")) {
                in_block_comment = false
            }
        } else if gs_string_starts(trimmed, "/*") == 1 {
            if !(trimmed.contains("*/")) {
                in_block_comment = true
            }
        } else if trimmed != "" && gs_string_starts(trimmed, "//") == 0 {
            muts normalized = trimmed
            if gs_string_starts(normalized, "pub ") == 1 {
                normalized = strip_prefix_word(normalized, "pub ")
            }
            if gs_string_starts(normalized, "async ") == 1 {
                normalized = strip_prefix_word(normalized, "async ")
            }

            muts label = ""
            if gs_string_starts(normalized, "fn ") == 1 {
                lt sym = extract_ident_prefix(strip_prefix_word(normalized, "fn "))
                if sym != "" { label = "fn " + sym + "()" }
            } else if gs_string_starts(normalized, "class ") == 1 {
                lt sym = extract_ident_prefix(strip_prefix_word(normalized, "class "))
                if sym != "" { label = "class " + sym }
            } else if gs_string_starts(normalized, "struct ") == 1 {
                lt sym = extract_ident_prefix(strip_prefix_word(normalized, "struct "))
                if sym != "" { label = "struct " + sym }
            } else if gs_string_starts(normalized, "enm ") == 1 {
                lt sym = extract_ident_prefix(strip_prefix_word(normalized, "enm "))
                if sym != "" { label = "enm " + sym }
            } else if gs_string_starts(normalized, "impl ") == 1 {
                lt sym = extract_ident_prefix(strip_prefix_word(normalized, "impl "))
                if sym != "" { label = "impl " + sym }
            } else if gs_string_starts(normalized, "cn ") == 1 {
                lt sym = extract_ident_prefix(strip_prefix_word(normalized, "cn "))
                if sym != "" { label = "cn " + sym }
            }

            if label != "" {
                result = result + label + "  :" + line_no + "\t" + line_no + "\n"
            }
        }

        line_no = line_no + 1
    }

    ret result
}

pub fn extract_document_words(source: string): string {
    muts words = base_completions()
    muts rem = source
    muts done = false

    while !done {
        lt has_nl = rem.contains("\n")
        muts line_text = rem
        if has_nl {
            lt parts = rem.split_once("\n")
            line_text = parts[0]
            rem = parts[1]
        } else {
            done = true
        }

        muts normalized = gs_string_trim(line_text)
        if gs_string_starts(normalized, "pub ") == 1 {
            normalized = strip_prefix_word(normalized, "pub ")
        }
        if gs_string_starts(normalized, "async ") == 1 {
            normalized = strip_prefix_word(normalized, "async ")
        }

        muts sym = ""
        if gs_string_starts(normalized, "fn ") == 1 {
            sym = extract_ident_prefix(strip_prefix_word(normalized, "fn "))
        } else if gs_string_starts(normalized, "class ") == 1 {
            sym = extract_ident_prefix(strip_prefix_word(normalized, "class "))
        } else if gs_string_starts(normalized, "struct ") == 1 {
            sym = extract_ident_prefix(strip_prefix_word(normalized, "struct "))
        } else if gs_string_starts(normalized, "enm ") == 1 {
            sym = extract_ident_prefix(strip_prefix_word(normalized, "enm "))
        } else if gs_string_starts(normalized, "lt ") == 1 {
            sym = extract_ident_prefix(strip_prefix_word(normalized, "lt "))
        } else if gs_string_starts(normalized, "let ") == 1 {
            sym = extract_ident_prefix(strip_prefix_word(normalized, "let "))
        } else if gs_string_starts(normalized, "muts ") == 1 {
            sym = extract_ident_prefix(strip_prefix_word(normalized, "muts "))
        } else if gs_string_starts(normalized, "cn ") == 1 {
            sym = extract_ident_prefix(strip_prefix_word(normalized, "cn "))
        }

        if sym != "" {
            words = words + sym + "\n"
        }
    }

    ret words
}

fn parse_leading_int(text: string): int {
    muts digits = ""
    for ch in text {
        if ch >= "0" && ch <= "9" {
            digits = digits + ch
        } else {
            break
        }
    }
    if digits == "" { ret 1 }
    ret atoi(digits)
}

pub fn parse_check_errors(output: string): string {
    muts result = ""
    muts rem = output
    muts done = false

    while !done {
        lt has_nl = rem.contains("\n")
        muts line_text = rem
        if has_nl {
            lt parts = rem.split_once("\n")
            line_text = parts[0]
            rem = parts[1]
        } else {
            done = true
        }

        lt trimmed = gs_string_trim(line_text)
        if gs_string_starts(trimmed, "Error at line ") == 1 {
            lt after_prefix = strip_prefix_word(trimmed, "Error at line ")
            lt line_num = parse_leading_int(after_prefix)
            muts msg = trimmed
            if (after_prefix.contains(":")) {
                lt msg_parts = after_prefix.split_once(":")
                msg = gs_string_trim(msg_parts[1])
            }
            if msg == "" { msg = trimmed }
            result = result + line_num + "\t" + msg + "\n"
        }
    }

    ret result
}

pub fn starter_template(kind: string): string {
    if kind == "rt_app" {
        ret "import rt\n\nlt count = 0\nlt counter_label = 0\n\nfn increment() {\n    count = count + 1\n    rt::set_label_text(counter_label, \"Compteur : \" + count)\n}\n\nrt::application()\nlt win = rt::window(\"Application Rt\", 480, 280)\nlt root = rt::vbox()\nrt::set_margins(root, 16, 16, 16, 16)\nrt::set_spacing(root, 10)\n\ncounter_label = rt::label(\"Compteur : 0\")\nlt btn = rt::button(\"Incrémenter\")\nrt::on_click(btn, increment)\n\nrt::add(root, counter_label)\nrt::add(root, btn)\nrt::set_layout(win, root)\nrt::show(win)\nrt::exec()\n"
    }
    if kind == "class_module" {
        ret "golem mon_module\n\nclass Compteur {\n    valeur: int\n}\n\nimpl Compteur {\n    pub fn nouveau(initial: int): Compteur {\n        ret new Compteur { valeur: initial }\n    }\n\n    pub fn incrementer(self, delta: int): int {\n        self.valeur = self.valeur + delta\n        ret self.valeur\n    }\n}\n\nfn main() {\n    lt c = new Compteur { valeur: 10 }\n    println(\"Valeur : \" + c.incrementer(5))\n}\n"
    }
    ret "// Nouveau script GoScript\nimport os\n\nfn saluer(nom: string): string {\n    ret f\"Bonjour {nom} depuis GoScript !\"\n}\n\nfn main() {\n    println(saluer(\"Monde\"))\n    println(\"Répertoire : \" + os::getcwd())\n}\n"
}
