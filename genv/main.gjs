// Genv — virtual environments for GoScript.
// Use: gd -c genv <init|list|info|activate|sync|remove> [name]
import os
import fs

fn shell_quote(value: string): string {
    muts quoted = "'"
    for ch in value {
        if ch == "'" { quoted = quoted + "'\\''" }
        else { quoted = quoted + ch }
    }
    ret quoted + "'"
}

fn install_tool(name: string, bin_dir: string) {
    lt source = gs_which(name)
    if source == "" {
        println("Outil absent du PATH : " + name)
    }
    if source != "" {
        lt resolved = gs_string_trim(sysf("readlink -f " + shell_quote(source)))
        if resolved == "" { resolved = source }
        lt destination = bin_dir + "/" + name
        lt copied = gs_fs_copy_tree(resolved, destination)
        if copied == 1 {
            gs_fs_executable(destination)
            println("Installé dans bin : " + name)
        }
        if copied == 0 { println("Échec de copie : " + name) }
    }
}

fn launch_env(name: string) {
    lt target = os::getcwd() + "/envs/" + name
    lt configured = fs::exists(target + "/gsvenv.cfg")
    if configured {
        lt prompt = "(" + name + " env) \\u@\\h:~# "
        lt command = "export GOSCRIPT_ENV=" + shell_quote(target) + "; " +
            "export GOSCRIPT_SHARE_DIR=" + shell_quote(target + "/lib/goscript") + "; " +
            "export PATH=" + shell_quote(target + "/bin") + ":\"$PATH\"; " +
            "export PS1=" + shell_quote(prompt) + "; " +
            "exec bash --noprofile --norc -i"
        println("Genv — environnement " + name + ". Tape exit pour revenir.")
        sh(command)
    }
    if configured == false { println("Environnement introuvable : " + name) }
}

fn main() {
    lt args = ARGV
    lt argc = args.len()
    if argc == 0 {
        println("Genv — environnements GoScript")
        println("Usage: gd -c genv <init|list|info|activate|env|sync|remove> [nom]")
    }
    if argc > 0 {
        lt command = args[0]
        muts recognized = false
        if command == "init" {
            recognized = true
            if argc < 2 { println("Usage: gd -c genv init <nom>") }
            if argc > 1 {
                lt name = args[1]
                lt valid = gs_fs_valid_component(name)
                if valid == 0 { println("Nom invalide : pas de slash ni d'espaces.") }
                if valid == 1 {
                    lt root = os::getcwd() + "/envs"
                    lt target = root + "/" + name
                    lt already_exists = fs::exists(target)
                    if already_exists { println("Environnement déjà présent : " + target) }
                    if already_exists == false {
                        lt made = fs::mkdir(target + "/bin")
                        if made {
                            fs::mkdir(target + "/include")
                            fs::mkdir(target + "/lib/goscript")
                            fs::mkdir(target + "/packages")
                            lt source_lib = os::getcwd() + "/lib"
                            lt copied = gs_fs_copy_tree(source_lib, target + "/lib/goscript")
                            if copied == 1 {
                                install_tool("gd", target + "/bin")
                                install_tool("gld", target + "/bin")
                                install_tool("gbc", target + "/bin")
                                fs::write(target + "/gsvenv.cfg", "name=" + name + "\nversion=1\n")
                                lt activate = "_GENV_OLD_PATH=\"${PATH:-}\"\n" +
                                    "_GENV_OLD_SHARE_DIR=\"${GOSCRIPT_SHARE_DIR:-}\"\n" +
                                    "_GENV_OLD_ENV=\"${GOSCRIPT_ENV:-}\"\n" +
                                    "export GOSCRIPT_ENV=\"$(cd \"$(dirname \"${BASH_SOURCE[0]}\")/..\" && pwd -P)\"\n" +
                                    "export GOSCRIPT_SHARE_DIR=\"$GOSCRIPT_ENV/lib/goscript\"\n" +
                                    "export PATH=\"$GOSCRIPT_ENV/bin:$PATH\"\n" +
                                    "deactivate() { export PATH=\"$_GENV_OLD_PATH\"; if [ -n \"$_GENV_OLD_SHARE_DIR\" ]; then export GOSCRIPT_SHARE_DIR=\"$_GENV_OLD_SHARE_DIR\"; else unset GOSCRIPT_SHARE_DIR; fi; if [ -n \"$_GENV_OLD_ENV\" ]; then export GOSCRIPT_ENV=\"$_GENV_OLD_ENV\"; else unset GOSCRIPT_ENV; fi; unset _GENV_OLD_PATH _GENV_OLD_SHARE_DIR _GENV_OLD_ENV; unset -f deactivate; }\n"
                                fs::write(target + "/bin/activate", activate)
                                println("Environnement créé : " + target)
                                println("Activation : source " + target + "/bin/activate")
                            }
                            if copied == 0 {
                                println("Échec de copie de la bibliothèque GoScript.")
                                fs::remove(target)
                            }
                        }
                        if made == false { println("Impossible de créer : " + target) }
                    }
                }
            }
        }
        if command == "list" {
            recognized = true
            lt root = os::getcwd() + "/envs"
            lt root_exists = fs::exists(root)
            if root_exists {
                lt entries = os::list_dir(root)
                if entries == "" { println("Aucun environnement dans " + root) }
                if entries != "" { println(entries) }
            }
            if root_exists == false { println("Aucun environnement dans " + root) }
        }
        if command == "activate" {
            recognized = true
            if argc < 2 { println("Usage: gd -c genv activate <nom>") }
            if argc > 1 {
                lt name = args[1]
                lt valid = gs_fs_valid_component(name)
                if valid == 1 {
                    lt target = os::getcwd() + "/envs/" + name
                    lt configured = fs::exists(target + "/gsvenv.cfg")
                    if configured {
                        println("Dans ton shell, exécute : source " + target + "/bin/activate")
                    }
                    if configured == false { println("Environnement introuvable : " + name) }
                }
                if valid == 0 { println("Nom d'environnement invalide.") }
            }
        }
        if command == "env" {
            recognized = true
            if argc < 2 { println("Usage: gd -c genv env <nom>") }
            if argc > 1 {
                lt name = args[1]
                lt valid = gs_fs_valid_component(name)
                if valid == 1 { launch_env(name) }
                if valid == 0 { println("Nom d'environnement invalide.") }
            }
        }
        if command == "info" {
            recognized = true
            if argc < 2 { println("Usage: gd -c genv info <nom>") }
            if argc > 1 {
                lt name = args[1]
                lt valid = gs_fs_valid_component(name)
                if valid == 1 {
                    lt target = os::getcwd() + "/envs/" + name
                    lt configured = fs::exists(target + "/gsvenv.cfg")
                    if configured {
                        println("Nom : " + name)
                        println("Dossier : " + target)
                        println("Bibliothèque : " + target + "/lib/goscript")
                        println("Configuration :")
                        println(fs::read(target + "/gsvenv.cfg"))
                    }
                    if configured == false { println("Environnement introuvable : " + name) }
                }
                if valid == 0 { println("Nom d'environnement invalide.") }
            }
        }
        if command == "sync" {
            recognized = true
            if argc < 2 { println("Usage: gd -c genv sync <nom>") }
            if argc > 1 {
                lt name = args[1]
                lt valid = gs_fs_valid_component(name)
                if valid == 1 {
                    lt target = os::getcwd() + "/envs/" + name
                    lt configured = fs::exists(target + "/gsvenv.cfg")
                    if configured {
                        lt source_lib = os::getcwd() + "/lib"
                        lt has_source = fs::exists(source_lib + "/__builtin__.gjs")
                        if has_source {
                            lt copied = gs_fs_copy_tree(source_lib, target + "/lib/goscript")
                            if copied == 1 {
                                install_tool("gd", target + "/bin")
                                install_tool("gld", target + "/bin")
                                install_tool("gbc", target + "/bin")
                                println("Bibliothèque et outils GoScript actualisés : " + name)
                            }
                            if copied == 0 { println("Échec de mise à jour de la bibliothèque.") }
                        }
                        if has_source == false { println("Bibliothèque GoScript introuvable : " + source_lib) }
                    }
                    if configured == false { println("Environnement introuvable : " + name) }
                }
                if valid == 0 { println("Nom d'environnement invalide.") }
            }
        }
        if command == "remove" {
            recognized = true
            if argc < 2 { println("Usage: gd -c genv remove <nom>") }
            if argc > 1 {
                lt name = args[1]
                lt valid = gs_fs_valid_component(name)
                if valid == 1 {
                    lt target = os::getcwd() + "/envs/" + name
                    lt configured = fs::exists(target + "/gsvenv.cfg")
                    if configured {
                        fs::remove(target)
                        println("Environnement supprimé : " + name)
                    }
                    if configured == false { println("Environnement introuvable : " + name) }
                }
                if valid == 0 { println("Nom d'environnement invalide.") }
            }
        }
        if command == "help" {
            recognized = true
            println("Usage: gd -c genv <init|list|info|activate|env|sync|remove> [nom]")
        }
        if recognized == false {
            println("Commande inconnue : " + command)
            println("Usage: gd -c genv <init|list|info|activate|env|sync|remove> [nom]")
        }
    }
}
