// Keep these lists aligned with src/lexer/scanner.l and src/parser/parser.y.
const KEYWORDS = [
  "_", "allow_ffi", "as", "async", "await", "break", "catch", "cn",
  "continue", "else", "enm", "except", "export", "extends", "false",
  "finally", "fn", "for", "from", "golem", "if", "impl", "import", "in",
  "jmp", "lambda", "let", "loop", "lt", "match", "map", "muts", "new",
  "nil", "nnl", "only", "packet", "pub", "raise", "ret", "return",
  "sandbox", "security", "sh", "spawn", "struct", "class", "switch",
  "sysf", "throw", "timeout", "true", "try", "type", "unsafe", "use",
  "whith", "with", "dict",
];

// Primitive types plus the generic type names accepted by the parser.
const TYPES = ["int", "float", "string", "bool", "void", "any", "dict", "map"];

// Built-in expressions/functions implemented by the evaluator or bundled
// __builtin__.gjs. `sysf` and `sh` are keywords/expressions, not callables.
const BUILTINS = [
  ["print", "print(value: any)", "Writes one value to standard output without adding a newline. It accepts no argument when no output is needed."],
  ["println", "println(value: any)", "Writes one value followed by a newline. Calling `println()` with no argument writes a blank line."],
  ["open", "open(path: string, mode: string = \"rb\"): string", "Reads a file and returns its contents. The optional mode is read-only: `r`, `rt`, or `rb`."],
  ["type_of", "type_of(value: any): string", "Returns the runtime type name: `int`, `float`, `string`, `bool`, `array`, `dict`, `function`, or `unknown`."],
  ["len", "len(value: any): int", "Counts the items in an iterable value. Strings and arrays also provide `.len()` and `.length()` methods."],
  ["str", "str(value: any): string", "Converts a value to its string representation."],
  ["atoi", "atoi(value: string): int", "Converts a string to an integer. An empty or nil value returns `0`."],
  ["typeod", "typeod(value: any): string", "Returns a type name as a string. The bundled implementation distinguishes `nil` and `bool`; other values currently return `string`."],
  ["inputln", "inputln(): string", "Reads one line from standard input."],
  ["exit", "exit(code: int): void", "Terminates the current process with the given exit code."],
];

// Standard-library package names and shipped GoScript library modules.
const MODULES = [
  "b64", "config", "crypto", "db", "deepseek", "error", "fmt", "fs",
  "gcsv", "groq", "gsql", "http", "httplib", "io", "json", "math", "net",
  "nn", "openv", "os", "random", "s256", "shttp", "sqlite", "std",
  "strean", "strings", "tar", "tensor", "time", "tui", "ui", "urllib", "xzip",
];

const KEYWORD_SNIPPETS = [
  ["fn", "fn ${1:name}(${2}) {\n\t$0\n}", "Function declaration"],
  ["pub fn", "pub fn ${1:name}(${2}) {\n\t$0\n}", "Public function declaration"],
  ["async fn", "async fn ${1:name}(${2}) {\n\t$0\n}", "Asynchronous function declaration"],
  ["if", "if ${1:condition} {\n\t$0\n}", "Conditional block"],
  ["else", "else {\n\t$0\n}", "Else block"],
  ["for", "for ${1:item} in ${2:items} {\n\t$0\n}", "For-in loop"],
  ["while", "while ${1:condition} {\n\t$0\n}", "While loop"],
  ["loop", "loop {\n\t$0\n}", "Infinite loop"],
  ["match", "match ${1:value} {\n\t${2:pattern} => ${3:result}\n}", "Match expression"],
  ["try", "try {\n\t${1:body}\n} catch (${2:error}) {\n\t$0\n}", "Try/catch statement"],
  ["struct", "struct ${1:Name} {\n\t${2:field}: ${3:type}\n}", "Struct declaration"],
  ["class", "class ${1:Name} {\n\t${2:field}: ${3:type}\n}\n\nimpl ${1:Name} {\n\t$0\n}", "Struct alias with an implementation block"],
  ["enm", "enm ${1:Name} {\n\t${2:Variant}\n}", "Enum declaration"],
  ["impl", "impl ${1:Type} {\n\t$0\n}", "Implementation block"],
  ["import", "import ${1:module}", "Import a module"],
  ["use", "use ${1:module}::${2:name}", "Use a module member"],
  ["lt", "lt ${1:name} = ${2:value}", "Mutable variable declaration"],
  ["muts", "muts ${1:name} = ${2:value}", "Mutable variable declaration"],
  ["cn", "cn ${1:name} = ${2:value}", "Constant declaration"],
  ["with", "with ${1:resource} as ${2:name} {\n\t$0\n}", "With statement"],
];

function maskCommentsAndStrings(text) {
  let result = "";
  let state = "code";
  let quote = "";
  let quoteLength = 1;
  let escaped = false;
  for (let index = 0; index < text.length; index += 1) {
    const character = text[index];
    const next = text[index + 1];
    if (state === "line-comment") {
      if (character === "\n") {
        state = "code";
        result += "\n";
      } else {
        result += character === "\r" ? "\r" : " ";
      }
      continue;
    }
    if (state === "block-comment") {
      if (character === "*" && next === "/") {
        result += "  ";
        index += 1;
        state = "code";
      } else {
        result += character === "\n" || character === "\r" ? character : " ";
      }
      continue;
    }
    if (state === "string") {
      if (character === "\n" || character === "\r") {
        result += character;
        escaped = false;
        continue;
      }
      if (!escaped && text.startsWith(quote.repeat(quoteLength), index)) {
        result += " ".repeat(quoteLength);
        index += quoteLength - 1;
        state = "code";
        continue;
      }
      result += " ";
      if (escaped) escaped = false;
      else if (character === "\\") escaped = true;
      continue;
    }
    if (character === "/" && next === "/") {
      result += "  ";
      index += 1;
      state = "line-comment";
    } else if (character === "/" && next === "*") {
      result += "  ";
      index += 1;
      state = "block-comment";
    } else if (character === "\"" || character === "'") {
      quote = character;
      quoteLength = text.startsWith(character.repeat(3), index) ? 3 : 1;
      result += " ".repeat(quoteLength);
      index += quoteLength - 1;
      state = "string";
      escaped = false;
    } else {
      result += character;
    }
  }
  return result;
}

function splitTopLevel(source, start, end, delimiter = ",") {
  const parts = [];
  let partStart = start;
  let round = 0;
  let square = 0;
  let curly = 0;
  let angle = 0;
  for (let index = start; index < end; index += 1) {
    const character = source[index];
    if (character === "(") round += 1;
    else if (character === ")") round = Math.max(0, round - 1);
    else if (character === "[") square += 1;
    else if (character === "]") square = Math.max(0, square - 1);
    else if (character === "{") curly += 1;
    else if (character === "}") curly = Math.max(0, curly - 1);
    else if (character === "<" && (angle > 0 || /\b(?:dict|map)\s*$/.test(source.slice(start, index)))) angle += 1;
    else if (character === ">" && angle > 0) angle -= 1;
    else if (character === delimiter && round === 0 && square === 0 && curly === 0 && angle === 0) {
      parts.push({ start: partStart, end: index });
      partStart = index + 1;
    }
  }
  if (partStart < end || parts.length > 0) parts.push({ start: partStart, end });
  return parts;
}

function matchingDelimiter(source, start, open, close) {
  let depth = 0;
  for (let index = start; index < source.length; index += 1) {
    if (source[index] === open) depth += 1;
    else if (source[index] === close) {
      depth -= 1;
      if (depth === 0) return index;
    }
  }
  return -1;
}

function parseParameter(raw, masked) {
  const nameMatch = masked.match(/^\s*([A-Za-z_][A-Za-z0-9_]*)/);
  if (!nameMatch) return undefined;
  const name = nameMatch[1];
  const remainder = masked.slice(nameMatch[0].length);
  const rawRemainder = raw.slice(nameMatch[0].length);
  const equals = splitTopLevel(remainder, 0, remainder.length, "=");
  const beforeDefault = equals[0] ? remainder.slice(equals[0].start, equals[0].end) : remainder;
  const rawBeforeDefault = equals[0] ? rawRemainder.slice(equals[0].start, equals[0].end) : rawRemainder;
  const colon = beforeDefault.indexOf(":");
  const type = colon >= 0 ? rawBeforeDefault.slice(colon + 1).trim() : "";
  const hasDefault = equals.length > 1;
  const defaultValue = hasDefault ? rawRemainder.slice(equals[0].end + 1).trim() : "";
  return {
    name,
    type,
    defaultValue,
    optional: hasDefault,
    label: `${name}${type ? `: ${type}` : ""}${hasDefault ? ` = ${defaultValue}` : ""}`,
  };
}

function leadingDocumentation(text, start) {
  const before = text.slice(0, start);
  const lines = before.split(/\r?\n/);
  let index = lines.length - 1;
  while (index >= 0 && lines[index].trim() === "") index -= 1;
  const comments = [];
  while (index >= 0 && /^\s*\/\//.test(lines[index])) {
    comments.unshift(lines[index].replace(/^\s*\/\/\/?\s?/, "").trimEnd());
    index -= 1;
  }
  if (comments.length > 0) return comments.join("\n").trim();

  const end = lines.slice(0, index + 1).join("\n");
  const blockStart = end.lastIndexOf("/*");
  const blockEnd = end.lastIndexOf("*/");
  if (blockStart >= 0 && blockEnd >= blockStart && end.slice(blockEnd + 2).trim() === "") {
    return end.slice(blockStart + 2, blockEnd)
      .split(/\r?\n/)
      .map((line) => line.replace(/^\s*\* ?/, "").trimEnd())
      .join("\n")
      .trim();
  }
  return "";
}

function collectFunctionDeclarations(text, options = {}) {
  const source = maskCommentsAndStrings(text);
  const declaration = /^[ \t]*(?:(?:pub|async)[ \t]+)*fn[ \t]+([A-Za-z_][A-Za-z0-9_]*)[ \t]*\(/gm;
  const functions = [];
  for (const match of source.matchAll(declaration)) {
    const name = match[1];
    const open = source.indexOf("(", match.index + match[0].length - 1);
    const close = matchingDelimiter(source, open, "(", ")");
    if (close < 0) continue;
    const prefix = source.slice(match.index, open);
    const isPublic = /\bpub\b/.test(prefix);
    if (options.publicOnly && !isPublic) continue;
    const isAsync = /\basync\b/.test(prefix);
    const nameStart = match.index + match[0].lastIndexOf(name);
    const parameterRanges = splitTopLevel(source, open + 1, close);
    const parameterDetails = parameterRanges
      .map(({ start, end }) => parseParameter(text.slice(start, end), source.slice(start, end)))
      .filter(Boolean);
    let after = close + 1;
    while (after < source.length && /\s/.test(source[after])) after += 1;
    let bodyStart = after;
    while (bodyStart < source.length && source[bodyStart] !== "{" && source[bodyStart] !== "\n" && source[bodyStart] !== ";") bodyStart += 1;
    const headerTail = source.slice(close + 1, bodyStart).trim();
    const returnMatch = headerTail.match(/^:\s*([\s\S]+)$/);
    const returnType = returnMatch ? text.slice(close + 1, bodyStart).trim().replace(/^:\s*/, "") : "";
    const rawParameters = text.slice(open + 1, close).trim();
    const callableSignature = `${name}(${rawParameters})${returnType ? `: ${returnType}` : ""}`;
    const modifiers = [isPublic ? "pub" : "", isAsync ? "async" : ""].filter(Boolean);
    const declarationSignature = `${modifiers.length ? `${modifiers.join(" ")} ` : ""}fn ${callableSignature}`;
    functions.push({
      name,
      kind: "fn",
      parameters: parameterDetails.map((parameter) => parameter.name),
      parameterDetails,
      returnType,
      isPublic,
      isAsync,
      signature: declarationSignature,
      callableSignature,
      documentation: leadingDocumentation(text, match.index),
      nameStart,
      nameEnd: nameStart + name.length,
      declarationStart: match.index,
    });
  }
  return functions;
}

function collectDocumentSymbols(text) {
  const source = maskCommentsAndStrings(text);
  const symbols = collectFunctionDeclarations(text);
  const declaration = /^[ \t]*(?:pub[ \t]+)?(struct|class|enm|impl|packet|lt|let|muts|cn)[ \t]+([A-Za-z_][A-Za-z0-9_]*)/gm;
  for (const match of source.matchAll(declaration)) {
    const [, kind, name] = match;
    const nameStart = match.index + match[0].lastIndexOf(name);
    symbols.push({
      name,
      kind,
      parameters: [],
      nameStart,
      nameEnd: nameStart + name.length,
    });
  }
  symbols.sort((left, right) => left.nameStart - right.nameStart);
  return symbols;
}

function collectImports(text) {
  const imports = new Map();
  const source = maskCommentsAndStrings(text);
  const declaration = /^\s*import\s+((?:\.{1,2})?[A-Za-z_][A-Za-z0-9_.]*)(?:\s+as\s+([A-Za-z_][A-Za-z0-9_]*))?/gm;
  for (const match of source.matchAll(declaration)) {
    const modulePath = match[1].replace(/^\.+/, "");
    const alias = match[2] || modulePath.split(".").at(-1);
    imports.set(alias, modulePath.replace(/^(lib|modules|stdlib)\./, ""));
  }
  return imports;
}

function collectModuleFunctions(text, options = {}) {
  const functions = collectFunctionDeclarations(text, options);
  if (options.detailed) return functions;
  return functions.map(({ name, parameters }) => ({ name, parameters }));
}

module.exports = {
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
};
