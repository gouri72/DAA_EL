#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <time.h>

#define MAX_NODES 50
#define MAX_EDGES 500

/* ─────────────────────────────────────────────
   DATA STRUCTURES
───────────────────────────────────────────── */

typedef struct {
    int u, v, weight;
    int active; /* 1 = live, 0 = failed */
} Edge;

typedef struct {
    int parent[MAX_NODES];
    int rank[MAX_NODES];
    int n;
} UnionFind;

typedef struct {
    int u, v, weight;
    int step;
    char note[128];
} StepRecord;

typedef struct {
    StepRecord steps[MAX_EDGES];
    int count;
    long long comparisons;
    long long unions;
    int nodes_visited;
} AlgoResult;

/* ─────────────────────────────────────────────
   UNION-FIND OPERATIONS
───────────────────────────────────────────── */

void uf_init(UnionFind *uf, int n) {
    uf->n = n;
    for (int i = 0; i < n; i++) {
        uf->parent[i] = i;
        uf->rank[i] = 0;
    }
}

int uf_find(UnionFind *uf, int x) {
    if (uf->parent[x] != x)
        uf->parent[x] = uf_find(uf, uf->parent[x]); /* path compression */
    return uf->parent[x];
}

int uf_union(UnionFind *uf, int x, int y) {
    int rx = uf_find(uf, x);
    int ry = uf_find(uf, y);
    if (rx == ry) return 0; /* already connected */
    /* union by rank */
    if (uf->rank[rx] < uf->rank[ry]) { int t = rx; rx = ry; ry = t; }
    uf->parent[ry] = rx;
    if (uf->rank[rx] == uf->rank[ry]) uf->rank[rx]++;
    return 1;
}

int uf_connected(UnionFind *uf, int x, int y) {
    return uf_find(uf, x) == uf_find(uf, y);
}

/* ─────────────────────────────────────────────
   KRUSKAL'S ALGORITHM
───────────────────────────────────────────── */

int edge_cmp(const void *a, const void *b) {
    return ((Edge*)a)->weight - ((Edge*)b)->weight;
}

void kruskal(int n, Edge *edges, int m, AlgoResult *res) {
    res->count = 0;
    res->comparisons = 0;
    res->unions = 0;
    res->nodes_visited = n;

    /* copy & sort active edges */
    Edge sorted[MAX_EDGES];
    int sm = 0;
    for (int i = 0; i < m; i++)
        if (edges[i].active) sorted[sm++] = edges[i];
    qsort(sorted, sm, sizeof(Edge), edge_cmp);

    UnionFind uf;
    uf_init(&uf, n);

    int mst_edges = 0;
    for (int i = 0; i < sm && mst_edges < n - 1; i++) {
        res->comparisons++;
        int u = sorted[i].u, v = sorted[i].v, w = sorted[i].weight;
        if (!uf_connected(&uf, u, v)) {
            uf_union(&uf, u, v);
            res->unions++;
            StepRecord *sr = &res->steps[res->count++];
            sr->u = u; sr->v = v; sr->weight = w;
            sr->step = res->count;
            snprintf(sr->note, 128,
                "Add edge (%d↔%d, latency=%d ms) — spans two components",
                u, v, w);
            mst_edges++;
        } else {
            StepRecord *sr = &res->steps[res->count++];
            sr->u = u; sr->v = v; sr->weight = w;
            sr->step = -(res->count); /* negative = skipped */
            snprintf(sr->note, 128,
                "Skip edge (%d↔%d, latency=%d ms) — would form cycle",
                u, v, w);
        }
    }
}

/* ─────────────────────────────────────────────
   PRIM'S ALGORITHM
───────────────────────────────────────────── */

void prim(int n, Edge *edges, int m, int start, AlgoResult *res) {
    res->count = 0;
    res->comparisons = 0;
    res->unions = 0;
    res->nodes_visited = 0;

    /* adjacency list approach via matrix for simplicity */
    int cost[MAX_NODES][MAX_NODES];
    for (int i = 0; i < n; i++)
        for (int j = 0; j < n; j++)
            cost[i][j] = INT_MAX;

    for (int i = 0; i < m; i++) {
        if (!edges[i].active) continue;
        int u = edges[i].u, v = edges[i].v, w = edges[i].weight;
        cost[u][v] = w;
        cost[v][u] = w;
    }

    int in_mst[MAX_NODES] = {0};
    int key[MAX_NODES];
    int parent[MAX_NODES];
    for (int i = 0; i < n; i++) { key[i] = INT_MAX; parent[i] = -1; }
    key[start] = 0;

    for (int iter = 0; iter < n; iter++) {
        /* pick min-key vertex not in MST */
        int u = -1;
        for (int i = 0; i < n; i++) {
            res->comparisons++;
            if (!in_mst[i] && (u == -1 || key[i] < key[u])) u = i;
        }
        if (u == -1 || key[u] == INT_MAX) break;
        in_mst[u] = 1;
        res->nodes_visited++;

        if (parent[u] != -1) {
            StepRecord *sr = &res->steps[res->count++];
            sr->u = parent[u]; sr->v = u; sr->weight = key[u];
            sr->step = res->count;
            snprintf(sr->note, 128,
                "Grow MST: attach node %d via (%d↔%d, latency=%d ms)",
                u, parent[u], u, key[u]);
            res->unions++;
        } else {
            StepRecord *sr = &res->steps[res->count++];
            sr->u = u; sr->v = u; sr->weight = 0;
            sr->step = res->count;
            snprintf(sr->note, 128, "Start from node %d", u);
        }

        /* relax neighbours */
        for (int v = 0; v < n; v++) {
            res->comparisons++;
            if (!in_mst[v] && cost[u][v] != INT_MAX && cost[u][v] < key[v]) {
                key[v] = cost[u][v];
                parent[v] = u;
            }
        }
    }
}

/* ─────────────────────────────────────────────
   EDGE FAILURE & REROUTING
   Strategy: permanently remove the failed edge, then use BFS
   to find an alternate path between the failed edge endpoints.
───────────────────────────────────────────── */

typedef struct {
    int found;
    int u, v, weight;
    int path[MAX_NODES];
    int path_length;
    int path_weight;
    char analysis[512];
    long long comparisons;
} RerouteResult;

void reroute(int n, Edge *edges, int m,
             int fail_u, int fail_v, RerouteResult *rr) {
    rr->comparisons = 0;
    rr->found = 0;
    rr->u = -1;
    rr->v = -1;
    rr->weight = -1;
    rr->path_length = 0;
    rr->path_weight = 0;

    int visited[MAX_NODES] = {0};
    int parent[MAX_NODES];
    int queue[MAX_NODES];
    int front = 0, rear = 0;

    for (int i = 0; i < n; i++) parent[i] = -1;

    visited[fail_u] = 1;
    queue[rear++] = fail_u;

    while (front < rear) {
        int u = queue[front++];
        if (u == fail_v) break;

        for (int i = 0; i < m; i++) {
            rr->comparisons++;
            if (!edges[i].active) continue;
            if ((edges[i].u == fail_u && edges[i].v == fail_v) ||
                (edges[i].u == fail_v && edges[i].v == fail_u)) continue;

            int next = -1;
            if (edges[i].u == u) next = edges[i].v;
            else if (edges[i].v == u) next = edges[i].u;

            if (next != -1 && !visited[next]) {
                visited[next] = 1;
                parent[next] = u;
                queue[rear++] = next;
                if (next == fail_v) {
                    front = rear;
                    break;
                }
            }
        }
    }

    if (visited[fail_v]) {
        int rev[MAX_NODES];
        int len = 0;
        for (int cur = fail_v; cur != -1; cur = parent[cur]) {
            rev[len++] = cur;
            if (cur == fail_u) break;
        }

        rr->path_length = len;
        for (int i = 0; i < len; i++) {
            rr->path[i] = rev[len - 1 - i];
        }

        int total = 0;
        for (int i = 0; i < rr->path_length - 1; i++) {
            int a = rr->path[i];
            int b = rr->path[i + 1];
            for (int j = 0; j < m; j++) {
                if (!edges[j].active) continue;
                if ((edges[j].u == a && edges[j].v == b) ||
                    (edges[j].u == b && edges[j].v == a)) {
                    total += edges[j].weight;
                    break;
                }
            }
        }

        rr->found = 1;
        rr->u = rr->path_length > 1 ? rr->path[0] : -1;
        rr->v = rr->path_length > 1 ? rr->path[1] : -1;
        rr->weight = total;
        rr->path_weight = total;
        snprintf(rr->analysis, 512,
            "Edge (%d<->%d) is permanently removed. BFS found an alternate "
            "route from %d to %d using %d edge(s), total latency %d ms.",
            fail_u, fail_v, fail_u, fail_v, rr->path_length - 1, total);
    } else {
        snprintf(rr->analysis, 512,
            "Edge (%d<->%d) is permanently removed. BFS could not reach node %d "
            "from node %d, so no alternate path exists in the remaining graph.",
            fail_u, fail_v, fail_v, fail_u);
    }
}

/* ─────────────────────────────────────────────
   JSON OUTPUT HELPERS
───────────────────────────────────────────── */

void print_steps_json(AlgoResult *res) {
    printf("[");
    for (int i = 0; i < res->count; i++) {
        StepRecord *s = &res->steps[i];
        int accepted = s->step > 0;
        printf("{\"step\":%d,\"u\":%d,\"v\":%d,\"weight\":%d,"
               "\"accepted\":%s,\"note\":\"%s\"}",
               abs(s->step), s->u, s->v, s->weight,
               accepted ? "true" : "false", s->note);
        if (i < res->count - 1) printf(",");
    }
    printf("]");
}

/* ─────────────────────────────────────────────
   MAIN  –  dispatch via argv[1] command
───────────────────────────────────────────── */

int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "{\"error\":\"No command given\"}\n");
        return 1;
    }

    /* ── KRUSKAL ──────────────────────────────
       Usage: network kruskal <n> <m> <u0> <v0> <w0> ...
    ─────────────────────────────────────────── */
    if (strcmp(argv[1], "kruskal") == 0) {
        if (argc < 5) { fprintf(stderr, "{\"error\":\"kruskal args\"}\n"); return 1; }
        int n = atoi(argv[2]);
        int m = atoi(argv[3]);
        Edge edges[MAX_EDGES];
        for (int i = 0; i < m; i++) {
            int base = 4 + i * 3;
            edges[i].u = atoi(argv[base]);
            edges[i].v = atoi(argv[base+1]);
            edges[i].weight = atoi(argv[base+2]);
            edges[i].active = 1;
        }
        AlgoResult res;
        kruskal(n, edges, m, &res);

        /* count accepted */
        int accepted = 0, total_w = 0;
        for (int i = 0; i < res.count; i++)
            if (res.steps[i].step > 0) { accepted++; total_w += res.steps[i].weight; }

        printf("{\"algorithm\":\"kruskal\","
               "\"mst_weight\":%d,\"mst_edges\":%d,\"nodes\":%d,"
               "\"comparisons\":%lld,\"unions\":%lld,"
               "\"time_complexity\":\"O(E log E)\","
               "\"space_complexity\":\"O(V + E)\","
               "\"steps\":", total_w, accepted, n,
               res.comparisons, res.unions);
        print_steps_json(&res);
        printf("}");
        return 0;
    }

    /* ── PRIM ─────────────────────────────────
       Usage: network prim <n> <m> <start> <u0> <v0> <w0> ...
    ─────────────────────────────────────────── */
    if (strcmp(argv[1], "prim") == 0) {
        if (argc < 6) { fprintf(stderr, "{\"error\":\"prim args\"}\n"); return 1; }
        int n = atoi(argv[2]);
        int m = atoi(argv[3]);
        int start = atoi(argv[4]);
        Edge edges[MAX_EDGES];
        for (int i = 0; i < m; i++) {
            int base = 5 + i * 3;
            edges[i].u = atoi(argv[base]);
            edges[i].v = atoi(argv[base+1]);
            edges[i].weight = atoi(argv[base+2]);
            edges[i].active = 1;
        }
        AlgoResult res;
        prim(n, edges, m, start, &res);

        int total_w = 0;
        for (int i = 0; i < res.count; i++)
            if (res.steps[i].step > 0 && res.steps[i].u != res.steps[i].v)
                total_w += res.steps[i].weight;

        printf("{\"algorithm\":\"prim\","
               "\"mst_weight\":%d,\"mst_edges\":%d,\"nodes\":%d,"
               "\"comparisons\":%lld,\"unions\":%lld,"
               "\"time_complexity\":\"O(V^2)\","
               "\"space_complexity\":\"O(V + E)\","
               "\"steps\":", total_w, res.nodes_visited > 0 ? res.nodes_visited-1 : 0,
               n, res.comparisons, res.unions);
        print_steps_json(&res);
        printf("}");
        return 0;
    }

    /* ── REROUTE ──────────────────────────────
       Usage: network reroute <n> <m> <fail_u> <fail_v> <u0> <v0> <w0> ...
    ─────────────────────────────────────────── */
    if (strcmp(argv[1], "reroute") == 0) {
        if (argc < 7) { fprintf(stderr, "{\"error\":\"reroute args\"}\n"); return 1; }
        int n = atoi(argv[2]);
        int m = atoi(argv[3]);
        int fail_u = atoi(argv[4]);
        int fail_v = atoi(argv[5]);
        Edge edges[MAX_EDGES];
        for (int i = 0; i < m; i++) {
            int base = 6 + i * 3;
            edges[i].u = atoi(argv[base]);
            edges[i].v = atoi(argv[base+1]);
            edges[i].weight = atoi(argv[base+2]);
            edges[i].active = 1;
        }
        RerouteResult rr;
        reroute(n, edges, m, fail_u, fail_v, &rr);

        printf("{\"found\":%s,\"failed_u\":%d,\"failed_v\":%d,"
               "\"replacement_u\":%d,\"replacement_v\":%d,\"replacement_weight\":%d,"
               "\"path_length\":%d,\"path_weight\":%d,\"path\":[",
               rr.found ? "true" : "false",
               fail_u, fail_v,
               rr.u, rr.v, rr.weight,
               rr.path_length, rr.path_weight);
        for (int i = 0; i < rr.path_length; i++) {
            printf("%d", rr.path[i]);
            if (i < rr.path_length - 1) printf(",");
        }
        printf("],\"comparisons\":%lld,"
               "\"time_complexity\":\"O(V + E)\","
               "\"space_complexity\":\"O(V)\","
               "\"analysis\":\"%s\"}",
               rr.comparisons, rr.analysis);
        return 0;
    }

    fprintf(stderr, "{\"error\":\"Unknown command: %s\"}\n", argv[1]);
    return 1;
}

