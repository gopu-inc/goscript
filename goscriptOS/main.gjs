// GoscriptOS : environnement interactif hébergé.
fn show_help() {
    println("Commandes disponibles")
    println("  help     afficher cette aide")
    println("  version  afficher la version")
    println("  ls       lister les fichiers en mémoire")
    println("  cat      choisir un fichier à lire")
    println("  edit     modifier note.txt")
    println("  clear    effacer le terminal")
    println("  exit     quitter GoscriptOS")
}

fn main() {
    muts note = "Bienvenue dans GoscriptOS !"
    muts running = true
    println("========================================")
    println("            GoscriptOS 0.1")
    println("========================================")
    println("Tape help pour afficher les commandes.")
    while running {
        print("goscriptOS> ")
        lt command = gs_read_line()
        if command == "help" {
            show_help()
        } else if command == "version" {
            println("GoscriptOS 0.1 (hébergé)")
        } else if command == "ls" {
            println("welcome.txt")
            println("note.txt")
        } else if command == "cat" {
            print("Nom du fichier : ")
            lt name = gs_read_line()
            if name == "welcome.txt" {
                println("GoscriptOS est écrit en Goscript.")
            } else if name == "note.txt" {
                println(note)
            } else {
                println("Fichier introuvable.")
            }
        } else if command == "edit" {
            print("Nouveau contenu de note.txt : ")
            note = gs_read_line()
            println("Note enregistrée en mémoire.")
        } else if command == "clear" {
            print("\033[2J\033[H")
        } else if command == "exit" || command == "" {
            running = false
        } else {
            println("Commande inconnue. Tape help.")
        }
    }
    println("GoscriptOS arrêté.")
    ret 0
}
