const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const test = require("node:test");
const {
  BUILTINS,
  KEYWORDS,
  MODULES,
  TYPES,
  collectDocumentSymbols,
  collectImports,
  collectModuleFunctions,
} = require("../completion-data");

const root = path.resolve(__dirname, "..");
const readJson = (relativePath) => JSON.parse(fs.readFileSync(path.join(root, relativePath), "utf8"));

test("extension manifest points at valid Goscript icon, grammar, snippets, and completion provider", () => {
  const manifest = readJson("package.json");
  assert.equal(manifest.publisher, "gopu-inc");
  assert.equal(manifest.version, "2.0.3");
  assert.equal(manifest.main, "./extension.js");
  assert(manifest.contributes.languages[0].extensions.includes(".gjs"));
  assert(fs.existsSync(path.join(root, manifest.icon)));
  assert(fs.existsSync(path.join(root, manifest.contributes.grammars[0].path)));
  assert(fs.existsSync(path.join(root, manifest.contributes.iconThemes[0].path)));
  assert(fs.existsSync(path.join(root, "extension.js")));
});

test("workspace settings activate Goscript file icons and associate all source extensions", () => {
  const manifest = readJson("package.json");
  const settings = readJson(".vscode/settings.json");
  const associations = settings["files.associations"];
  const theme = manifest.contributes.iconThemes.find((entry) => entry.id === "goscript-file-icons");

  assert(theme);
  assert.equal(settings["workbench.iconTheme"], theme.id);
  assert(fs.existsSync(path.join(root, "icons", "goscript.svg")));
  for (const extension of [".gjs", ".gos", ".gscript"]) {
    assert(manifest.contributes.languages[0].extensions.includes(extension));
    assert.equal(associations[`*${extension}`], "goscript");
  }
});

test("completion vocabulary contains the implemented language and standard library names", () => {
  for (const word of ["_", "fn", "lt", "let", "cn", "muts", "ret", "enm", "class", "with", "whith", "try", "catch", "finally", "throw", "raise", "await", "spawn", "sysf", "sh"]) {
    assert(KEYWORDS.includes(word), `Missing Goscript token: ${word}`);
  }
  for (const name of ["println", "len", "str", "atoi", "inputln", "open", "type_of", "exit"]) {
    assert(BUILTINS.some(([builtin]) => builtin === name), `Missing builtin completion: ${name}`);
  }
  for (const expression of ["sysf", "sh"]) assert(KEYWORDS.includes(expression));
  for (const moduleName of ["fs", "json", "math", "net", "nn", "std", "tensor"]) {
    assert(MODULES.includes(moduleName), `Missing standard module completion: ${moduleName}`);
  }
  assert(TYPES.includes("float"));
  assert(!TYPES.includes("[]"));
  const parser = fs.readFileSync(path.join(root, "src/parser/parser.y"), "utf8");
  assert.match(parser, /TOKEN_LBRACKET TOKEN_RBRACKET type/);
});

test("document symbol completion recognizes Goscript declarations and ignores comments", () => {
  const source = [
    "/* fn hidden() {} */",
    "pub async fn fetch(url: string, retries: int = 2) { }",
    "struct User {",
    "  name: string",
    "}",
    "enm State { Ready }",
    "lt active = true",
    "// fn commented() {}",
  ].join("\n");
  const symbols = collectDocumentSymbols(source);
  assert.deepEqual(symbols.map(({ name }) => name), ["fetch", "User", "State", "active"]);
  assert.deepEqual(symbols[0].parameters, ["url", "retries"]);
});

test("document symbol extraction ignores declarations inside strings and keeps source offsets", () => {
  const source = [
    'let example = "fn fake() {} // not a comment"',
    'let block = """',
    "fn also_fake() {}",
    '"""',
    "fn real(value: string) {}",
  ].join("\n");
  const symbols = collectDocumentSymbols(source);
  assert.deepEqual(symbols.map(({ name }) => name), ["example", "block", "real"]);
  assert.equal(source.slice(symbols[2].nameStart, symbols[2].nameEnd), "real");
});

test("import aliases map to the declared Goscript module path", () => {
  const imports = collectImports("// import ignored\nlet example = \"import fake\"\nimport net.socket as sock\nimport json\nimport .lib.tui as tui");
  assert.equal(imports.get("sock"), "net.socket");
  assert.equal(imports.get("json"), "json");
  assert.equal(imports.get("tui"), "tui");
  assert.equal(imports.has("ignored"), false);
  assert.equal(imports.has("fake"), false);
});

test("module function signatures are extracted for imported-member completion", () => {
  const functions = collectModuleFunctions("/* fn hidden() {} */\npub fn get(url: string): string { ret url }\nfn close(handle: int) {}");
  assert.deepEqual(functions, [
    { name: "get", parameters: ["url"] },
    { name: "close", parameters: ["handle"] },
  ]);
});

test("manifest exposes syntax checking and editor intelligence", () => {
  const manifest = readJson("package.json");
  assert(manifest.contributes.commands.some(({ command }) => command === "goscript.check"));
  assert.equal(manifest.contributes.configuration.properties["goscript.checkOnSave"].default, true);
  assert.equal(manifest.contributes.configuration.properties["goscript.compilerPath"].default, "gd");
});
