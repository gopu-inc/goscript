const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const test = require("node:test");

const root = path.resolve(__dirname, "..");
const scanner = fs.readFileSync(path.join(root, "src/lexer/scanner.l"), "utf8");
const grammar = JSON.parse(fs.readFileSync(path.join(root, "syntaxes/goscript.tmLanguage.json"), "utf8"));

function patterns(value, result = []) {
  if (Array.isArray(value)) {
    for (const entry of value) patterns(entry, result);
  } else if (value && typeof value === "object") {
    if (typeof value.match === "string") result.push(value.match);
    for (const entry of Object.values(value)) patterns(entry, result);
  }
  return result;
}

test("TextMate grammar recognizes every word token declared by the lexer", () => {
  const grammarPatterns = patterns(grammar);
  const lexerWords = [...scanner.matchAll(/^\s*"([A-Za-z_][A-Za-z0-9_]*)"\s*\{\s*return TOKEN_[A-Z0-9_]+;/gm)]
    .map((match) => match[1]);
  lexerWords.push("golem");
  const uniqueWords = [...new Set(lexerWords)];
  const missing = uniqueWords.filter((word) => !grammarPatterns.some((source) => {
    try {
      return new RegExp(`^(?:${source})$`).test(word);
    } catch {
      return false;
    }
  }));
  assert.deepEqual(missing, [], `Unhighlighted lexer keywords: ${missing.join(", ")}`);
});

test("TextMate grammar recognizes each operator token declared by the lexer", () => {
  const operatorSection = scanner.split("/*              OPÉRATEURS")[1]?.split("/*              DÉLIMITEURS")[0] || "";
  const lexerOperators = [...operatorSection.matchAll(/^\s*"([^"]+)"\s*\{\s*return TOKEN_/gm)]
    .map((match) => match[1]);
  const grammarPatterns = patterns(grammar);
  const missing = lexerOperators.filter((operator) => !grammarPatterns.some((source) => {
    try {
      return new RegExp(`^(?:${source})$`).test(operator);
    } catch {
      return false;
    }
  }));
  assert.deepEqual(missing, [], `Unhighlighted lexer operators: ${missing.join(", ")}`);
});

test("grammar covers Goscript's real string, number, comment, and bracket forms", () => {
  const repository = grammar.repository;
  assert(repository.strings.patterns.some((entry) => entry.begin === 'f"'));
  assert(repository.strings.patterns.some((entry) => entry.begin === "f'"));
  assert(repository.strings.patterns.some((entry) => entry.begin === "'"));
  assert(repository.comments.patterns.some((entry) => entry.match === "//.*$"));
  assert(repository.comments.patterns.some((entry) => entry.begin === "/\\*" && entry.end === "\\*/"));
  assert(repository.numbers.patterns.some((entry) => /0x/.test(entry.match)));
  assert(repository.numbers.patterns.some((entry) => /0b/.test(entry.match)));
  assert(repository.numbers.patterns.some((entry) => /\\\./.test(entry.match)));
});
