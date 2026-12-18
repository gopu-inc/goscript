const assert = require("node:assert/strict");
const Module = require("node:module");
const test = require("node:test");
const { activate } = require("../extension");

class Range {
  constructor(start, end) {
    this.start = start;
    this.end = end;
  }
}

class Document {
  constructor(text) {
    this.text = text;
    this.uri = { toString: () => "file:///test.gjs" };
  }

  getText(range) {
    if (!range) return this.text;
    return this.text.slice(this.offsetAt(range.start), this.offsetAt(range.end));
  }

  lineAt(line) {
    const text = this.text.split("\n")[line];
    return { text };
  }

  positionAt(offset) {
    const preceding = this.text.slice(0, offset).split("\n");
    return { line: preceding.length - 1, character: preceding.at(-1).length };
  }

  offsetAt(position) {
    return this.text.split("\n").slice(0, position.line).join("\n").length
      + (position.line ? 1 : 0) + position.character;
  }

  getWordRangeAtPosition(position, expression) {
    const offset = this.offsetAt(position);
    const globalExpression = new RegExp(expression.source, "g");
    for (const match of this.text.matchAll(globalExpression)) {
      if (match.index <= offset && offset <= match.index + match[0].length) {
        return new Range(this.positionAt(match.index), this.positionAt(match.index + match[0].length));
      }
    }
    return undefined;
  }
}

function createVscodeMock() {
  const providers = {};
  const disposable = { dispose() {} };
  const vscode = {
    CompletionItemKind: { Function: 1, Class: 2, Variable: 3, Keyword: 4, Snippet: 5, Module: 6 },
    DiagnosticSeverity: { Error: 0 },
    SymbolKind: { Function: 1, Class: 2, Variable: 3 },
    Position: class { constructor(line, character) { Object.assign(this, { line, character }); } },
    Range,
    CompletionItem: class { constructor(label, kind) { Object.assign(this, { label, kind }); } },
    SnippetString: class { constructor(value) { this.value = value; } },
    MarkdownString: class { constructor(value) { this.value = value; } },
    Hover: class { constructor(contents, range) { Object.assign(this, { contents, range }); } },
    Location: class { constructor(uri, range) { Object.assign(this, { uri, range }); } },
    SignatureHelp: class {},
    SignatureInformation: class { constructor(label, documentation) { Object.assign(this, { label, documentation }); } },
    ParameterInformation: class { constructor(label, documentation) { Object.assign(this, { label, documentation }); } },
    DocumentSymbol: class {
      constructor(name, detail, kind, range, selectionRange) {
        Object.assign(this, { name, detail, kind, range, selectionRange });
      }
    },
    languages: {
      createDiagnosticCollection: () => ({ delete() {}, dispose() {} }),
      registerCompletionItemProvider: (_selector, provider) => { providers.completion = provider; return disposable; },
      registerDocumentSymbolProvider: (_selector, provider) => { providers.symbols = provider; return disposable; },
      registerHoverProvider: (_selector, provider) => { providers.hover = provider; return disposable; },
      registerSignatureHelpProvider: (_selector, provider) => { providers.signature = provider; return disposable; },
      registerDefinitionProvider: (_selector, provider) => { providers.definition = provider; return disposable; },
    },
    window: {
      createOutputChannel: () => ({ appendLine() {}, dispose() {} }),
      showErrorMessage() {},
      showInformationMessage() {},
    },
    commands: { registerCommand: () => disposable },
    workspace: {
      getConfiguration: () => ({ get: (_name, fallback) => fallback }),
      workspaceFolders: [],
      onDidSaveTextDocument: () => disposable,
      onDidCloseTextDocument: () => disposable,
      createFileSystemWatcher: () => ({
        onDidCreate() {}, onDidChange() {}, onDidDelete() {}, dispose() {},
      }),
    },
  };
  return { vscode, providers };
}

test("activation registers symbols, detailed local hovers, signature help, and navigation", async () => {
  const { vscode, providers } = createVscodeMock();
  const originalLoad = Module._load;
  Module._load = function load(request, parent, isMain) {
    return request === "vscode" ? vscode : originalLoad.call(this, request, parent, isMain);
  };
  try {
    activate({ subscriptions: [] });
  } finally {
    Module._load = originalLoad;
  }

  const document = new Document("/// Greets one user.\nfn greet(name: string, times: int = 1): string {}\nlt user = 1\ngreet(\"Ada\", )\n");
  const symbols = providers.symbols.provideDocumentSymbols(document);
  assert.deepEqual(symbols.map(({ name }) => name), ["greet", "user"]);
  const hover = await providers.hover.provideHover(document, { line: 1, character: 5 });
  assert.match(hover.contents.value, /fn greet\(name: string, times: int = 1\): string/);
  assert.match(hover.contents.value, /Greets one user/);
  assert.match(hover.contents.value, /\*\*Returns:\*\* `string`/);

  const completions = await providers.completion.provideCompletionItems(
    document,
    { line: 1, character: 0 },
    { isCancellationRequested: false },
  );
  const print = completions.find((item) => item.label === "print");
  const shellExpression = completions.find((item) => item.label === "sysf");
  assert.match(print.detail, /^print\(value: any\)/);
  assert.equal(shellExpression.kind, vscode.CompletionItemKind.Keyword);
  assert.equal(completions.find((item) => item.label === "pub fn").kind, vscode.CompletionItemKind.Snippet);

  const moduleCompletions = await providers.completion.provideCompletionItems(
    new Document("import "),
    { line: 0, character: 7 },
    { isCancellationRequested: false },
  );
  assert(moduleCompletions.length > 0);
  assert(moduleCompletions.every((item) => item.kind === vscode.CompletionItemKind.Module));

  const signature = await providers.signature.provideSignatureHelp(document, { line: 3, character: 13 });
  assert.equal(signature.activeParameter, 1);
  assert.match(signature.signatures[0].parameters[1].label, /times: int = 1/);

  const definition = await providers.definition.provideDefinition(document, { line: 1, character: 6 });
  assert.equal(document.offsetAt(definition.range.start), document.text.indexOf("greet"));
});
