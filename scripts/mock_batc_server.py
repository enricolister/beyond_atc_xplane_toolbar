import asyncio
import json
import websockets

async def handler(websocket):
    print("[MOCK BATC] Client X-Plane 12 connesso!", flush=True)
    await websocket.send("LoadState: " + json.dumps({"stage": "ready", "loggedIn": True}))
    await websocket.send("Callsign: " + json.dumps({"full": "Alitalia 1234", "shortForm": "AZA1234"}))
    await websocket.send("Facility: LIRF Tower|118.700")
    await websocket.send("COM2: " + json.dumps({"label": "LIRF ATIS", "frequency": "121.850", "monitor": True}))
    await websocket.send("Frequencies: " + json.dumps([
        {"airport": "LIRF", "type": "ATIS", "frequency": "121.850"},
        {"airport": "LIRF", "type": "DEL",  "frequency": "121.725"},
        {"airport": "LIRF", "type": "GND",  "frequency": "121.900"},
        {"airport": "LIRF", "type": "TWR",  "frequency": "118.700"},
    ]))
    await websocket.send("ATC: Alitalia 1234, LIRF Tower, wind 250 at 8 knots, runway 25, cleared for takeoff.")
    await websocket.send("Actions: [Cleared for takeoff runway 25, Alitalia 1234¬Request taxi to gate]")

    try:
        async for message in websocket:
            print(f"[DA X-PLANE] {message}", flush=True)
            if message == "ping":
                await websocket.send("Pong: ok")
            elif message == "settings":
                await websocket.send("Settings: " + json.dumps({
                    "autoRespond": False,
                    "autoTune": False,
                    "displayPtt": True
                }))
            elif message.startswith("set_action:"):
                chosen = message.split(":", 1)[1].strip()
                await websocket.send(f"Player: {chosen}")
                await websocket.send("Actions: []")
            elif message.startswith("set_frequency:"):
                freq = message.split(":", 1)[1].strip()
                await websocket.send(f"Facility: Tuned Station|{freq}")
            elif message.startswith("set_frequency_com2:"):
                freq = message.split(":", 1)[1].strip()
                await websocket.send("COM2: " + json.dumps({
                    "label": "Tuned COM2",
                    "frequency": freq,
                    "monitor": True
                }))
    except websockets.exceptions.ConnectionClosed:
        print("[MOCK BATC] Client disconnesso.", flush=True)

async def main():
    async with websockets.serve(handler, "127.0.0.1", 41716):
        print("Mock BeyondATC server attivo su ws://127.0.0.1:41716 (Ctrl+C per uscire)", flush=True)
        await asyncio.Future()

if __name__ == "__main__":
    asyncio.run(main())
