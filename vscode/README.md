# Goscript for Visual Studio Code

This extension adds editor support for Goscript source files:

- Detects `.gjs` files as Goscript (also recognizes the legacy `.gos` and
  `.gscript` suffixes).
- Provides TextMate syntax highlighting for Goscript keywords, types,
  declarations, strings, f-strings, numbers, operators, and comments.
- Configures brace-based indentation, bracket pairing, and line/block comments.
- Includes snippets for common declarations and control-flow blocks.
- Provides completion suggestions for valid Goscript syntax and built-ins,
  local declarations, workspace modules, and public functions from imported
  modules.
- Shows detailed function hovers with parameter types, default values, return
  types, async status, and source comments. The same signatures are available
  while typing calls, including functions from imported workspace modules.
- Adds file-outline symbols and navigation to local and imported function
  declarations.
- Checks syntax on save and reports compiler diagnostics in the editor. Run
  **GoScript: Check Syntax** to check the current buffer on demand.
- Includes a blue Goscript `G` extension logo and a file icon theme for `.gjs`.

The extension uses `gd` from `PATH` by default. Set `goscript.compilerPath` to
the compiler executable when it is installed elsewhere; disable
`goscript.checkOnSave` to keep syntax checking manual. Checks use the compiler's
`--check` mode and never execute the source file.

## Try it from this repository

Start an Extension Development Host with:

```sh
code --extensionDevelopmentPath="$PWD" --new-window
```

This release is version `2.0.3`. To create a VSIX package, install
`@vscode/vsce` and run:

```sh
npx --yes @vscode/vsce package --no-dependencies --readme-path vscode/README.md
```

Then install the generated `.vsix` from the Extensions view using **Install
from VSIX...**.

The extension does not currently provide runtime debugging or type checking.
This repository selects **Goscript File Icons** in `.vscode/settings.json`.
In other workspaces, select it from **Preferences: File Icon Theme** after
installing the extension.
