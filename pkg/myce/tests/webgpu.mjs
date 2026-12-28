// SPDX-License-Identifier: MIT OR Apache-2.0
// node webgpu.mjs <chromium> <export/web> <server executable>
import { spawn } from "node:child_process";
import { once } from "node:events";
import { createServer } from "node:http";
import { readFile, mkdtemp, rm } from "node:fs/promises";
import { resolve } from "node:path";
import assert from "node:assert/strict";

async function exercise() {
  let frame, sent = 0, withheld = 0, delay = false;
  window.requestAnimationFrame = callback => { frame = callback; return 1; };
  window.cancelAnimationFrame = () => { frame = null; };
  window.WebSocket = class extends WebSocket {
    send(data) {
      if (delay) { withheld++; return; }
      sent++;
      super.send(data);
    }
  };
  const configure = GPUCanvasContext.prototype.configure;
  let device;
  GPUCanvasContext.prototype.configure = function(config) {
    device = config.device;
    configure.call(this,{...config,usage:config.usage | GPUTextureUsage.COPY_SRC});
  };
  const { ready } = await import("./mycelium-web.mjs");
  const session = await ready;
  const canvas = document.querySelector("canvas");
  if (!canvas.getContext("webgpu")) throw Error("unexpected Canvas fallback");
  const context = canvas.getContext("webgpu");
  const readback = device.createBuffer({size:1280,usage:GPUBufferUsage.MAP_READ|GPUBufferUsage.COPY_DST});
  let time = 0;
  async function draw() {
    if (!frame) throw Error(document.body.textContent);
    // The loading pass schedules its next frame only after pipeline creation.
    const next = frame;
    frame = null;
    await next(time);
    time += 17;
  }
  async function position() {
    const encoder = device.createCommandEncoder();
    encoder.copyTextureToBuffer({texture:context.getCurrentTexture(),origin:[0,90]},
      {buffer:readback,bytesPerRow:1280},[320,1]);
    device.queue.submit([encoder.finish()]);
    await readback.mapAsync(GPUMapMode.READ);
    const rgba = new Uint8Array(readback.getMappedRange()).slice();
    readback.unmap();
    if (navigator.gpu.getPreferredCanvasFormat()==="bgra8unorm") {
      for (let i=0;i<rgba.length;i+=4) [rgba[i],rgba[i+2]] = [rgba[i+2],rgba[i]];
    }
    let x = 0, n = 0;
    for (let i=0; i<320; i++) {
      if (rgba[i*4+1] > 140 && rgba[i*4+2] > 100 && rgba[i*4] < 125) { x += i; n++; }
    }
    return n >= 8 ? x/n : -1;
  }
  try {
    for (let i=0; i<120 && sent<4; i++) { await new Promise(resolve => setTimeout(resolve,17)); await draw(); }
    if (sent<4) throw Error("no multiplayer handshake");
    const start = await position();
    delay = true;
    dispatchEvent(new KeyboardEvent("keydown",{code:"KeyD"}));
    for (let i=0; i<5; i++) await draw();
    const end = await position();
    return {start,end,withheld};
  } finally { session.stop(); }
}

const [, , chrome, dir, binary] = process.argv;
const profile = await mkdtemp(resolve(dir,"../gpu-test-"));
const server = spawn(binary,["--port","0","--max-ticks","1800"]);
let browser, host;
try {
  const [line] = await once(server.stdout,"data");
  const port = Number(/port=(\d+)/.exec(line)[1]);
  const result = Promise.withResolvers();
  host = createServer(async (req,res) => {
    const path = new URL(req.url,"http://localhost").pathname;
    if (path === "/result") {
      let body = "";
      for await (const chunk of req) body += chunk;
      res.end();
      result.resolve(JSON.parse(body));
    } else if (path === "/") {
      res.setHeader("Content-Type","text/html");
      res.end(`<canvas width="320" height="180"></canvas><script type="module">
        (${exercise})().catch(error => ({error:String(error)})).then(value =>
          fetch("/result",{method:"POST",body:JSON.stringify(value)}));
      </script>`);
    } else if (/^\/[\w.-]+\.(wasm|mjs|bundle|shaders\.gz)$/.test(path)) {
      res.setHeader("Content-Type",path.endsWith("mjs") ? "text/javascript" : "application/octet-stream");
      res.end(await readFile(resolve(dir,path.slice(1))));
    } else res.writeHead(404).end();
  });
  host.listen(0,"127.0.0.1");
  await once(host,"listening");
  browser = spawn(chrome,["--headless","--enable-unsafe-webgpu","--no-first-run","--user-data-dir="+profile,
    "http://127.0.0.1:"+host.address().port+"/?connect=127.0.0.1:"+port],{stdio:"ignore"});
  browser.on("error",result.reject);
  browser.on("exit",code => result.reject(Error("Chromium exited "+code)));
  const timer = setTimeout(() => result.reject(Error("GPU test timeout")),25000);
  const pixels = await result.promise.finally(() => clearTimeout(timer));
  console.log(pixels);
  assert.ok(Math.abs(pixels.start-160) <= 2 && pixels.end > pixels.start+5 && pixels.withheld > 0);
} finally {
  if (browser?.kill()) await once(browser,"exit");
  host?.close();
  server.kill();
  await rm(profile,{recursive:true,force:true,maxRetries:3});
}
