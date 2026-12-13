// Run the shipped processes against the very same source bytes, without loading extension code.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const cp = require("node:child_process");
const [bin, schema, templates, scratch] = process.argv.slice(2).map(p => path.resolve(p));
const cwd = fs.mkdtempSync(path.join(scratch, "forms-"));
const folder = path.join(cwd, "control metadata");
fs.mkdirSync(folder);
const input = "form.aurora.ui";
const single = path.join(folder, "gauge.aurora.schema");
const copy = path.join(folder, "duplicate.aurora.schema");
const args = ["--schema-dir", folder];
function run(tool, params, expected, bytes) {
    const result = cp.spawnSync(path.join(bin, tool + ".exe"), params,
        {cwd, windowsHide: true, encoding: "utf8", input: bytes, timeout: 12000});
    if (result.error) throw result.error;
    assert(result.status !== null && (result.status === 0) === expected,
        tool + " " + params + " status=" + result.status + " " + result.stderr + result.stdout);
    return result.stdout;
}
const uri = "file:///form.aurora.ui";
function frame(method, params, id) {
    const body = JSON.stringify({jsonrpc:"2.0",method,params,id});
    return "Content-Length: " + Buffer.byteLength(body) + "\r\n\r\n" + body;
}
function check(phase, text, valid) {
    fs.writeFileSync(path.join(cwd, input), text);
    fs.copyFileSync(path.join(templates, phase === 'settings' ? 'settings' : 'monitor', input + '.preview'),
        path.join(cwd, input + '.preview'));
    const output = phase + ".auroraui";
    run("resource_compiler", ["--validate",input,...args], valid);
    run("resource_compiler", [input,output,...args], valid);
    assert.equal(fs.existsSync(path.join(cwd,output)), valid);
    run("designer_preview", ["--form",input,"--screenshot",phase+".png",...args], valid);
    run("designer_editor", ["--form",input,"--check",...args], valid);
    const line = text.split("\n").findIndex(t => t.includes("gauge "));
    const character = text.split("\n")[line].indexOf("percent=") + 3;
    const payload = frame("initialize",{},1) + frame("initialized",{}) +
        frame("textDocument/didOpen",{textDocument:{uri,version:1,text}}) +
        frame("textDocument/completion",{textDocument:{uri},position:{line,character}},2) +
        frame("shutdown",{},3) + frame("exit",{});
    const ok = phase !== "duplicate";
    const reply = run("aurora_lsp", args, ok, payload);
    if (ok) {
        const responses = reply.split(/Content-Length: \d+\r\n\r\n/).slice(1).map(x => JSON.parse(x));
        const diags = responses.find(x => x.method === "textDocument/publishDiagnostics").params.diagnostics;
        assert.equal(diags.length === 0, valid, JSON.stringify(diags));
        if (phase !== "missing") assert(responses.find(x => x.id === 2).result.some(x => x.label === "percent="));
    }
    console.log("PASS " + phase);
}
const read = name => fs.readFileSync(path.join(templates, name, input),"utf8");
const form = read("monitor");
check("missing",form,false);
fs.copyFileSync(schema,single);
check("monitor",form,true);
check("settings",read("settings"),true);
for (const value of ["0","64","100","oops","-1","125","nan","inf"]) {
    check("range-" + value, form.replace(/percent=\S+/, "percent="+value), ["0","64","100"].includes(value));
}
fs.copyFileSync(schema,copy);
check("duplicate",form,false);
fs.unlinkSync(copy);
check("repaired",form,true);
console.log("Process evidence " + cwd);
