golem compiler

// Produce a host-native executable from the currently supported typed subset.
// Output is machine code and has no Goscript runtime dependency.
pub fn compile_native(source_path: string, output_path: string): bool {
    ret gs_compile_native(source_path, output_path) == 1
}
