golem build

// Build a Linux desktop application package with its own gd runtime and the
// GoScript standard library. The user's computer does not need GoScript
// installed separately after the .deb is installed.
pub fn debian_app(project_root: string, entry: string, package_name: string,
                  version: string, output_path: string): bool {
    muts target = output_path
    if gs_string_ends(target, ".deb") == 0 { target = target + ".deb" }
    ret gs_build_deb(project_root, entry, package_name, version, target) == 1
}
