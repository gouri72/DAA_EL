import subprocess, json, os, random
from flask import Flask, render_template, request, jsonify

app = Flask(__name__)

BASE = os.path.dirname(os.path.abspath(__file__))
BINARY = os.path.join(BASE, "c_backend", "network.exe" if os.name == "nt" else "network")

def run_c(args):
    result = subprocess.run(
        [BINARY] + [str(a) for a in args],
        capture_output=True, text=True, timeout=10
    )
    if result.returncode != 0:
        raise RuntimeError(result.stderr or "C backend error")
    return json.loads(result.stdout)

@app.route("/")
def index():
    return render_template("index.html")

@app.route("/api/random_graph", methods=["POST"])
def random_graph():
    data = request.json
    n = max(3, min(12, int(data.get("nodes", 6))))
    density = float(data.get("density", 0.5))  # 0.3 – 0.9
    edges = []
    eid = 0
    for u in range(n):
        for v in range(u + 1, n):
            if random.random() < density:
                w = random.randint(5, 200)
                edges.append({"id": eid, "u": u, "v": v, "weight": w, "active": True})
                eid += 1
    # ensure connectivity
    for i in range(n - 1):
        if not any(e["u"] == i and e["v"] == i + 1 or
                   e["u"] == i + 1 and e["v"] == i for e in edges):
            edges.append({"id": eid, "u": i, "v": i + 1,
                          "weight": random.randint(5, 200), "active": True})
            eid += 1
    return jsonify({"nodes": n, "edges": edges})

@app.route("/api/kruskal", methods=["POST"])
def kruskal():
    data = request.json
    n = int(data["nodes"])
    edges = [e for e in data["edges"] if e["active"]]
    m = len(edges)
    args = ["kruskal", n, m]
    for e in edges:
        args += [e["u"], e["v"], e["weight"]]
    result = run_c(args)
    return jsonify(result)

@app.route("/api/prim", methods=["POST"])
def prim():
    data = request.json
    n = int(data["nodes"])
    start = int(data.get("start", 0))
    edges = [e for e in data["edges"] if e["active"]]
    m = len(edges)
    args = ["prim", n, m, start]
    for e in edges:
        args += [e["u"], e["v"], e["weight"]]
    result = run_c(args)
    return jsonify(result)

@app.route("/api/reroute", methods=["POST"])
def reroute():
    data = request.json
    n = int(data["nodes"])
    fail_u = int(data["fail_u"])
    fail_v = int(data["fail_v"])
    edges = data["edges"]
    m = len(edges)
    args = ["reroute", n, m, fail_u, fail_v]
    for e in edges:
        args += [e["u"], e["v"], e["weight"]]
    result = run_c(args)
    return jsonify(result)

if __name__ == "__main__":
    app.run(debug=True, port=5000)
