const assert = require("node:assert/strict");
const test = require("node:test");
const { parseCompilerDiagnostics } = require("../extension");

test("compiler diagnostics map compiler line errors to zero-based source lines", () => {
  const parsed = parseCompilerDiagnostics([
    "Error at line 3: syntax error near '}'",
    "Error: Parsing failed",
  ].join("\n"));
  assert.deepEqual(parsed, [{ line: 2, message: "syntax error near '}'" }]);
});

test("successful compiler output and unlocated errors do not become source diagnostics", () => {
  assert.deepEqual(parseCompilerDiagnostics("Syntax OK: test.gjs\n"), []);
  assert.deepEqual(parseCompilerDiagnostics("Error: Cannot open 'missing.gjs'\n"), []);
});
