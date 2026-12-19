// Bridge: engine (TCP, JSON lines) -> browsers (WebSocket). Nothing here touches the engine's hot path:
// it only reads what the engine's side thread sends, and it never writes back.
//
//   ENGINE_HOST (127.0.0.1)  ENGINE_PORT (9300)  WS_PORT (9301)
import net from "node:net";
import { WebSocketServer } from "ws";

const ENGINE_HOST = process.env.ENGINE_HOST ?? "127.0.0.1";
const ENGINE_PORT = Number(process.env.ENGINE_PORT ?? 9300);
const WS_PORT = Number(process.env.WS_PORT ?? 9301);

const wss = new WebSocketServer({ host: "127.0.0.1", port: WS_PORT });
let hello = null; // the engine's opening message, replayed to browsers that connect later
let engineUp = false;

const status = () => JSON.stringify({ t: "bridge", engine: engineUp });
const broadcast = (text) => {
  for (const c of wss.clients) if (c.readyState === 1) c.send(text);
};

wss.on("connection", (ws) => {
  ws.send(status());
  if (hello) ws.send(hello);
});
console.log(`bridge: websocket on ws://127.0.0.1:${WS_PORT}, engine at ${ENGINE_HOST}:${ENGINE_PORT}`);

function connect() {
  const sock = net.connect({ host: ENGINE_HOST, port: ENGINE_PORT });
  let buf = "";
  sock.setEncoding("utf8");
  sock.on("connect", () => {
    engineUp = true;
    console.log("bridge: engine connected");
    broadcast(status());
  });
  sock.on("data", (chunk) => {
    buf += chunk;
    let i;
    while ((i = buf.indexOf("\n")) >= 0) {
      const line = buf.slice(0, i);
      buf = buf.slice(i + 1);
      if (!line) continue;
      if (line.startsWith('{"t":"hello"')) hello = line;
      broadcast(line);
    }
  });
  const retry = () => {
    if (engineUp) {
      engineUp = false;
      console.log("bridge: engine disconnected");
      broadcast(status());
    }
    sock.destroy();
    setTimeout(connect, 1000);
  };
  sock.on("error", () => {});
  sock.on("close", retry);
}
connect();
