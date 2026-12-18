const path = require("node:path");
const os = require("node:os");
const fs = require("node:fs/promises");
const { spawn } = require("node:child_process");
const {
  BUILTINS,
  KEYWORDS,
  KEYWORD_SNIPPETS,
  MODULES,
  TYPES,
  collectDocumentSymbols,
  collectFunctionDeclarations,
  collectImports,
  collectModuleFunctions,
  maskCommentsAndStrings,
} = require("./completion-data");

const moduleIndexes = new Map();
const BUILTIN_MAP = new Map(BUILTINS.map(([name, signature, documentation]) => {
  const parsed = collectFunctionDeclarations(`fn ${signature} {}`)[0];
  return [name, { ...parsed, name, signature, documentation }];
}));
const METHOD_MAP = new Map([
  ["len", { name: "len", signature: "len(): int", returnType: "int", documentation: "Returns the number of characters, array items, or dictionary entries in the receiver." }],
  ["length", { name: "length", signature: "length(): int", returnType: "int", documentation: "Alias of `.len()` for strings, arrays, and dictionaries." }],
]);
const EXPRESSION_HOVERS = new Map([
  ["sysf", { signature: "sysf(command: string)", documentation: "Runs a system command and returns its standard output as a string. It is a GoScript expression, not a normal function." }],
  ["sh", { signature: "sh(command: string)", documentation: "Runs a system command and returns its exit status. It is a GoScript expression, not a normal function." }],
]);
const TYPE_DOCUMENTATION = new Map(TYPES.map((name) => [name, `GoScript type name: \`${name}\`. The parser accepts named types and array types such as \`[]${name}\`.`]));

function parseCompilerDiagnostics(stderr) {
  const diagnostics = [];
  for (const match of stderr.matchAll(/^Error at line (\d+): (.+)$/gm)) {
    diagnostics.push({ line: Number(match[1]) - 1, message: match[2] });
  }
  return diagnostics;
}

function wordAt(document, position) {
  const range = document.getWordRangeAtPosition(position, /[A-Za-z_][A-Za-z0-9_]*/);
  return range ? { name: document.getText(range), range } : undefined;
}

function getCompilerPath(vscodeApi) {
  return vscodeApi.workspace.getConfiguration("goscript").get("compilerPath", "gd");
}

function moduleNameForFile(file, folder) {
  const relativePath = path.relative(folder.uri.fsPath, file.fsPath).split(path.sep).join("/");
  let parts = relativePath.split("/");
  if (parts[0] === "packages" && parts[1] === "stdlib") {
    parts = parts.slice(2);
  } else if (["lib", "modules", "stdlib"].includes(parts[0])) {
    parts = parts.slice(1);
  }
  const filename = parts.pop();
  if (filename === "__self__.gjs") {
    return parts.join(".");
  }
  if (filename && filename.endsWith(".gjs")) {
    parts.push(filename.slice(0, -4));
  }
  return parts.filter(Boolean).join(".");
}

async function getWorkspaceModuleIndex(vscodeApi, folder) {
  const cacheKey = folder.uri.toString();
  if (moduleIndexes.has(cacheKey)) return moduleIndexes.get(cacheKey);

  const indexPromise = (async () => {
    const index = new Map();
    const files = await vscodeApi.workspace.findFiles(
      new vscodeApi.RelativePattern(folder, "**/*.gjs"),
      new vscodeApi.RelativePattern(folder, "**/{.git,build,__gocache__,node_modules,tests,vendor,.venv}/**"),
      5000,
    );
    await Promise.all(files.map(async (file) => {
      const relativePath = path.relative(folder.uri.fsPath, file.fsPath).split(path.sep).join("/");
      if (/(^|\/)(?:test_[^/]*|[^/]*\.test)\.gjs$/i.test(relativePath)) return;
      const moduleName = moduleNameForFile(file, folder);
      if (!moduleName) return;
      const source = Buffer.from(await vscodeApi.workspace.fs.readFile(file)).toString("utf8");
      const functions = collectModuleFunctions(source, { publicOnly: true, detailed: true });
      if (functions.length === 0) return;
      const current = index.get(moduleName) || new Map();
      for (const fn of functions) {
        if (!current.has(fn.name)) current.set(fn.name, { ...fn, uri: file });
      }
      index.set(moduleName, current);
    }));
    return index;
  })();
  moduleIndexes.set(cacheKey, indexPromise);
  try {
    return await indexPromise;
  } catch (error) {
    moduleIndexes.delete(cacheKey);
    throw error;
  }
}

function toCompletionItem(vscodeApi, label, kind, detail, insertText, documentation, sortText) {
  const item = new vscodeApi.CompletionItem(label, kind);
  item.detail = detail;
  if (insertText) item.insertText = new vscodeApi.SnippetString(insertText);
  if (documentation) item.documentation = new vscodeApi.MarkdownString(documentation);
  item.sortText = sortText;
  return item;
}

function functionCompletion(vscodeApi, fn, sortText = "2") {
  const parameters = fn.parameterDetails || (fn.parameters || []).map((name) => ({ name, label: name }));
  const snippetArguments = parameters.map((parameter, index) => `\${${index + 1}:${parameter.name}}`).join(", ");
  const insertText = `${fn.name}(${snippetArguments})`;
  const signature = fn.callableSignature || `${fn.name}(${parameters.map((parameter) => parameter.label || parameter.name).join(", ")})`;
  return toCompletionItem(
    vscodeApi,
    fn.name,
    vscodeApi.CompletionItemKind.Function,
    signature,
    insertText,
    fn.documentation,
    `${sortText}_${fn.name}`,
  );
}

function staticCompletions(vscodeApi, documentText, importContext, moduleNames = MODULES) {
  const items = [];
  const kind = vscodeApi.CompletionItemKind;
  const snippetsByPrefix = new Map(KEYWORD_SNIPPETS.map((entry) => [entry[0], entry]));

  if (importContext) {
    for (const moduleName of moduleNames) {
      items.push(toCompletionItem(vscodeApi, moduleName, kind.Module, "Goscript module", moduleName, null, `0_${moduleName}`));
    }
    return items;
  }

  for (const keyword of KEYWORDS) {
    const snippet = snippetsByPrefix.get(keyword);
    items.push(toCompletionItem(
      vscodeApi,
      keyword,
      snippet ? kind.Snippet : kind.Keyword,
      snippet ? snippet[2] : "Goscript keyword",
      snippet ? snippet[1] : keyword,
      null,
      `1_${keyword}`,
    ));
  }
  for (const [prefix, body, detail] of KEYWORD_SNIPPETS) {
    if (!prefix.includes(" ")) continue;
    items.push(toCompletionItem(
      vscodeApi,
      prefix,
      kind.Snippet,
      detail,
      body,
      null,
      `1_${prefix}`,
    ));
  }
  for (const [name, signature, documentation] of BUILTINS) {
    const parsed = collectFunctionDeclarations(`fn ${signature} {}`)[0];
    if (parsed) items.push(functionCompletion(vscodeApi, { ...parsed, name, documentation }, "0"));
  }
  for (const type of TYPES) {
    items.push(toCompletionItem(vscodeApi, type, kind.Class, "Goscript type", type, null, `1_${type}`));
  }
  for (const symbol of collectDocumentSymbols(documentText)) {
    if (symbol.kind === "fn") {
      items.push(functionCompletion(vscodeApi, symbol, "0"));
    } else {
      const symbolKind = symbol.kind === "lt" || symbol.kind === "let" || symbol.kind === "muts" || symbol.kind === "cn"
        ? kind.Variable
        : kind.Class;
      items.push(toCompletionItem(vscodeApi, symbol.name, symbolKind, `${symbol.kind} declaration`, symbol.name, null, `1_${symbol.name}`));
    }
  }
  return items;
}

function functionHoverMarkdown(fn, sourceLabel = "Function") {
  const signature = fn.declarationSignature || fn.signature || fn.callableSignature || `${fn.name}()`;
  const lines = [`\`\`\`goscript\n${signature}\n\`\`\``, `_${sourceLabel}_`];
  if (fn.documentation) lines.push(fn.documentation.trim());
  const parameters = fn.parameterDetails || [];
  if (parameters.length > 0) {
    lines.push("**Parameters**");
    for (const parameter of parameters) {
      const detail = [parameter.type ? `\`${parameter.type}\`` : "", parameter.defaultValue ? `default: \`${parameter.defaultValue}\`` : ""]
        .filter(Boolean)
        .join(" · ");
      lines.push(`- \`${parameter.name}\`${detail ? ` — ${detail}` : ""}`);
    }
  }
  if (fn.returnType) lines.push(`**Returns:** \`${fn.returnType}\``);
  if (fn.isAsync) lines.push("This function is asynchronous.");
  return lines.join("\n\n");
}

function qualifiedCall(document, word) {
  const line = document.lineAt(word.range.start.line).text;
  const beforeWord = line.slice(0, word.range.start.character);
  const match = beforeWord.match(/([A-Za-z_][A-Za-z0-9_]*)\s*(::|\.)\s*$/);
  return match ? { alias: match[1], separator: match[2], member: word.name } : undefined;
}

async function findImportedFunction(vscodeApi, document, moduleAlias, functionName) {
  const modulePath = collectImports(document.getText()).get(moduleAlias);
  if (!modulePath) return undefined;
  for (const folder of vscodeApi.workspace.workspaceFolders || []) {
    const index = await getWorkspaceModuleIndex(vscodeApi, folder);
    for (const [name, functions] of index) {
      if (name !== modulePath && !name.endsWith(`.${modulePath}`)) continue;
      const fn = functions.get(functionName);
      if (fn) return fn;
    }
  }
  return undefined;
}

function callContextAt(document, position) {
  const offset = document.offsetAt(position);
  const source = maskCommentsAndStrings(document.getText()).slice(0, offset);
  const openParens = [];
  for (let index = 0; index < source.length; index += 1) {
    if (source[index] === "(") openParens.push(index);
    else if (source[index] === ")") openParens.pop();
  }
  const open = openParens.at(-1);
  if (open === undefined) return undefined;
  const beforeOpen = source.slice(0, open);
  const match = beforeOpen.match(/([A-Za-z_][A-Za-z0-9_]*)\s*(?:(::|\.)\s*([A-Za-z_][A-Za-z0-9_]*))?\s*$/);
  if (!match) return undefined;
  const qualified = Boolean(match[2]);
  const argumentText = source.slice(open + 1);
  let activeParameter = 0;
  let round = 0;
  let square = 0;
  let curly = 0;
  for (const character of argumentText) {
    if (character === "(") round += 1;
    else if (character === ")") round = Math.max(0, round - 1);
    else if (character === "[") square += 1;
    else if (character === "]") square = Math.max(0, square - 1);
    else if (character === "{") curly += 1;
    else if (character === "}") curly = Math.max(0, curly - 1);
    else if (character === "," && round === 0 && square === 0 && curly === 0) activeParameter += 1;
  }
  return {
    name: qualified ? match[3] : match[1],
    alias: qualified ? match[1] : undefined,
    separator: qualified ? match[2] : undefined,
    activeParameter,
  };
}

function signatureInformation(vscodeApi, fn) {
  const signature = new vscodeApi.SignatureInformation(
    fn.callableSignature || fn.signature || `${fn.name}()`,
    fn.documentation ? new vscodeApi.MarkdownString(fn.documentation) : undefined,
  );
  signature.parameters = (fn.parameterDetails || (fn.parameters || []).map((name) => ({ name, label: name })))
    .map((parameter) => new vscodeApi.ParameterInformation(
      parameter.label || parameter.name,
      parameter.type ? new vscodeApi.MarkdownString(`Type: \`${parameter.type}\``) : undefined,
    ));
  return signature;
}

function activate(context) {
  const vscode = require("vscode");
  const diagnostics = vscode.languages.createDiagnosticCollection("goscript");
  const output = vscode.window.createOutputChannel("GoScript");
  const runningChecks = new Map();
  const latestChecks = new Map();
  let nextCheckId = 0;
  let compilerUnavailableNotified = false;
  const checker = async (document, showFailure) => {
    if (document.languageId !== "goscript") return;
    if (document.uri.scheme !== "file") {
      if (showFailure) void vscode.window.showErrorMessage("Save this GoScript file before checking its syntax.");
      return;
    }
    const uri = document.uri.toString();
    const checkId = ++nextCheckId;
    const documentVersion = document.version;
    latestChecks.set(uri, checkId);
    runningChecks.get(uri)?.kill();
    diagnostics.delete(document.uri);
    let tempDirectory;
    try {
      tempDirectory = await fs.mkdtemp(path.join(os.tmpdir(), "goscript-vscode-"));
      const tempFile = path.join(tempDirectory, path.basename(document.fileName || "untitled.gjs"));
      await fs.writeFile(tempFile, document.getText(), "utf8");
      if (latestChecks.get(uri) !== checkId || document.version !== documentVersion) return;
      const result = await new Promise((resolve) => {
        const child = spawn(getCompilerPath(vscode), ["--check", tempFile], {
          cwd: path.dirname(document.uri.fsPath),
          windowsHide: true,
        });
        runningChecks.set(uri, child);
        child.stdout.resume();
        let stderr = "";
        child.stderr.setEncoding("utf8");
        child.stderr.on("data", (chunk) => { stderr += chunk; });
        child.on("error", (error) => resolve({ error }));
        child.on("close", (code) => resolve({ code, stderr }));
      });
      if (latestChecks.get(uri) !== checkId || document.version !== documentVersion) return;
      if (result.error) {
        output.appendLine(`Unable to run GoScript compiler "${getCompilerPath(vscode)}": ${result.error.message}`);
        if (!compilerUnavailableNotified) {
          compilerUnavailableNotified = true;
          void vscode.window.showErrorMessage(
            `Could not run the GoScript compiler. Configure goscript.compilerPath or add "gd" to PATH.`,
          );
        }
        return;
      }
      const parsed = parseCompilerDiagnostics(result.stderr);
      if (result.code !== 0 && parsed.length === 0) {
        output.appendLine(`Syntax check failed for ${document.uri.fsPath}: ${result.stderr.trim() || `compiler exited with code ${result.code}`}`);
        output.show(true);
      }
      const items = parsed.map(({ line, message }) => {
        const lineNumber = Math.max(0, Math.min(line, document.lineCount - 1));
        const range = document.lineAt(lineNumber).range;
        const diagnostic = new vscode.Diagnostic(range, message, vscode.DiagnosticSeverity.Error);
        diagnostic.source = "GoScript";
        return diagnostic;
      });
      diagnostics.set(document.uri, items);
      if (showFailure && result.code === 0) {
        void vscode.window.showInformationMessage("GoScript syntax check passed.");
      }
    } catch (error) {
      output.appendLine(`Syntax check failed for ${document.uri.fsPath}: ${error.message}`);
      output.show(true);
      if (showFailure) void vscode.window.showErrorMessage(`GoScript syntax check failed: ${error.message}`);
    } finally {
      if (latestChecks.get(uri) === checkId) {
        runningChecks.delete(uri);
        latestChecks.delete(uri);
      }
      if (tempDirectory) await fs.rm(tempDirectory, { recursive: true, force: true });
    }
  };

  const provider = vscode.languages.registerCompletionItemProvider(
    { language: "goscript" },
    {
      async provideCompletionItems(document, position, cancellationToken) {
        const text = document.getText();
        const beforeCursor = document.lineAt(position.line).text.slice(0, position.character);
        const importContext = /^\s*(?:import|use)\s+[\w.]*$/i.test(beforeCursor);
        if (importContext) {
          const moduleNames = new Set(MODULES);
          for (const folder of vscode.workspace.workspaceFolders || []) {
            const index = await getWorkspaceModuleIndex(vscode, folder);
            for (const moduleName of index.keys()) moduleNames.add(moduleName);
          }
          if (cancellationToken.isCancellationRequested) return [];
          return staticCompletions(vscode, text, true, [...moduleNames]);
        }
        const moduleAccess = beforeCursor.match(/(?:^|[^A-Za-z0-9_])([A-Za-z_][A-Za-z0-9_]*)\s*(?:::|\.)\s*([A-Za-z_][A-Za-z0-9_]*)?$/);
        const useAccess = beforeCursor.match(/^\s*use\s+([A-Za-z_][A-Za-z0-9_.]*)\s*::\s*([A-Za-z_][A-Za-z0-9_]*)?$/);
        if (moduleAccess || useAccess) {
          const alias = useAccess?.[1] || moduleAccess[1];
          const prefix = useAccess?.[2] || moduleAccess?.[2] || "";
          const importedModule = collectImports(text).get(alias) || (useAccess ? alias : undefined);
          if (importedModule) {
            const members = new Map();
            for (const folder of vscode.workspace.workspaceFolders || []) {
              const index = await getWorkspaceModuleIndex(vscode, folder);
              for (const [name, functions] of index) {
                if (name === importedModule || name.endsWith(`.${importedModule}`)) {
                  for (const [memberName, fn] of functions) members.set(memberName, fn);
                }
              }
            }
            if (cancellationToken.isCancellationRequested) return [];
            if (members.size > 0) {
              return [...members.values()]
                .filter((fn) => !prefix || fn.name.startsWith(prefix))
                .map((fn) => functionCompletion(vscode, fn));
            }
          }
        }
        return staticCompletions(vscode, text, importContext);
      },
    },
    ".",
    ":",
  );
  context.subscriptions.push(provider);

  const symbolsProvider = vscode.languages.registerDocumentSymbolProvider(
    { language: "goscript" },
    {
      provideDocumentSymbols(document) {
        return collectDocumentSymbols(document.getText()).map((symbol) => {
          const start = document.positionAt(symbol.nameStart);
          const end = document.positionAt(symbol.nameEnd);
          const range = new vscode.Range(start, end);
          const kind = symbol.kind === "fn"
            ? vscode.SymbolKind.Function
            : ["struct", "class", "enm", "impl", "packet"].includes(symbol.kind)
              ? vscode.SymbolKind.Class
              : vscode.SymbolKind.Variable;
          return new vscode.DocumentSymbol(symbol.name, symbol.kind, kind, range, range);
        });
      },
    },
  );
  context.subscriptions.push(symbolsProvider);

  const hoverProvider = vscode.languages.registerHoverProvider(
    { language: "goscript" },
    {
      async provideHover(document, position) {
        const word = wordAt(document, position);
        if (!word) return undefined;
        const local = collectFunctionDeclarations(document.getText()).find((fn) => fn.name === word.name);
        const qualified = qualifiedCall(document, word);
        const imported = qualified
          ? await findImportedFunction(vscode, document, qualified.alias, qualified.member)
          : undefined;
        const isImportedAlias = qualified && collectImports(document.getText()).has(qualified.alias);
        const method = qualified?.separator === "." && !isImportedAlias ? METHOD_MAP.get(word.name) : undefined;
        const builtin = qualified ? undefined : BUILTIN_MAP.get(word.name);
        const fn = local || imported || method || builtin;
        if (fn) {
          const source = local ? "Function in this file"
            : imported ? "Public function from an imported module"
              : method ? "Built-in method"
                : "GoScript built-in";
          return new vscode.Hover(new vscode.MarkdownString(functionHoverMarkdown(fn, source)), word.range);
        }
        const expression = EXPRESSION_HOVERS.get(word.name);
        if (expression) {
          const markdown = `\`\`\`goscript\n${expression.signature}\n\`\`\`\n\n${expression.documentation}`;
          return new vscode.Hover(new vscode.MarkdownString(markdown), word.range);
        }
        const symbol = collectDocumentSymbols(document.getText()).find((entry) => entry.name === word.name);
        const documentation = TYPE_DOCUMENTATION.get(word.name)
          || (symbol ? `\`${symbol.kind} ${symbol.name}\` is declared in this file.` : undefined);
        return documentation ? new vscode.Hover(new vscode.MarkdownString(documentation), word.range) : undefined;
      },
    },
  );
  context.subscriptions.push(hoverProvider);

  const signatureProvider = vscode.languages.registerSignatureHelpProvider(
    { language: "goscript" },
    {
      async provideSignatureHelp(document, position) {
        const call = callContextAt(document, position);
        if (!call) return undefined;
        let fn;
        if (call.alias) {
          fn = await findImportedFunction(vscode, document, call.alias, call.name);
          if (!fn && call.separator === "." && !collectImports(document.getText()).has(call.alias)) {
            fn = METHOD_MAP.get(call.name);
          }
        } else {
          fn = collectFunctionDeclarations(document.getText()).find((entry) => entry.name === call.name)
            || BUILTIN_MAP.get(call.name);
        }
        if (!fn) return undefined;
        const help = new vscode.SignatureHelp();
        help.signatures = [signatureInformation(vscode, fn)];
        help.activeSignature = 0;
        help.activeParameter = Math.min(call.activeParameter, Math.max(0, help.signatures[0].parameters.length - 1));
        return help;
      },
    },
    { triggerCharacters: ["(", ","], retriggerCharacters: [")"] },
  );
  context.subscriptions.push(signatureProvider);

  const definitionProvider = vscode.languages.registerDefinitionProvider(
    { language: "goscript" },
    {
      async provideDefinition(document, position) {
        const word = wordAt(document, position);
        if (!word) return undefined;
        const qualified = qualifiedCall(document, word);
        if (qualified) {
          const imported = await findImportedFunction(vscode, document, qualified.alias, qualified.member);
          if (imported?.uri && Number.isInteger(imported.nameStart)) {
            const targetDocument = await vscode.workspace.openTextDocument(imported.uri);
            const targetStart = targetDocument.positionAt(imported.nameStart);
            const targetEnd = targetDocument.positionAt(imported.nameEnd);
            return new vscode.Location(imported.uri, new vscode.Range(targetStart, targetEnd));
          }
        }
        const symbol = collectDocumentSymbols(document.getText()).find((entry) => entry.name === word.name);
        if (!symbol) return undefined;
        const start = document.positionAt(symbol.nameStart);
        const end = document.positionAt(symbol.nameEnd);
        return new vscode.Location(document.uri, new vscode.Range(start, end));
      },
    },
  );
  context.subscriptions.push(definitionProvider);

  context.subscriptions.push(vscode.commands.registerCommand("goscript.check", async () => {
    const document = vscode.window.activeTextEditor?.document;
    if (!document || document.languageId !== "goscript") {
      void vscode.window.showInformationMessage("Open a GoScript file to check its syntax.");
      return;
    }
    await checker(document, true);
  }));
  context.subscriptions.push(vscode.workspace.onDidSaveTextDocument((document) => {
    if (vscode.workspace.getConfiguration("goscript").get("checkOnSave", true)) {
      void checker(document, false);
    }
  }));
  context.subscriptions.push(vscode.workspace.onDidCloseTextDocument((document) => {
    diagnostics.delete(document.uri);
    const uri = document.uri.toString();
    latestChecks.delete(uri);
    runningChecks.get(uri)?.kill();
    runningChecks.delete(uri);
  }));
  context.subscriptions.push(diagnostics, output);
  context.subscriptions.push({
    dispose() {
      for (const process of runningChecks.values()) process.kill();
      runningChecks.clear();
      latestChecks.clear();
    },
  });

  const watcher = vscode.workspace.createFileSystemWatcher("**/*.gjs");
  watcher.onDidCreate(() => moduleIndexes.clear());
  watcher.onDidChange(() => moduleIndexes.clear());
  watcher.onDidDelete(() => moduleIndexes.clear());
  context.subscriptions.push(watcher);
}

function deactivate() {
  moduleIndexes.clear();
}

module.exports = { activate, deactivate, parseCompilerDiagnostics };
