// Nouveau script GoScript
import os

fn saluer(nom: string): string {
    ret f"Bonjour {nom} depuis GoScript !"
}

fn main() {
    println(saluer("Monde"))
    println("Répertoire : " + os::getcwd())
}
