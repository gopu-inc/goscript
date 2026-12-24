golem template

// Replace {{key}} placeholders from a dictionary. Values must be strings.
pub fn render(source: string, values: any): string {
    ret render_parts(source, values)
}

fn render_parts(source: string, values: any): string {
    lt before = source.split_once("{{")
    lt body = before[1]
    lt token = body.split_once("}}")
    lt key_name = token[0]
    lt replacement = values[key_name]
    ret before[0] + replacement + token[1]
}
