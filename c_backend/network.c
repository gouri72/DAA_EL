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
   Strategy: remove failed edge, find lowest-weight
   replacement edge that reconnects the two components
   using Union-Find on remaining MST edges.
───────────────────────────────────────────── */

typedef struct {
    int found;
    int u, v, weight;
    int mst_edges_before;
    int mst_edges_after;
    char analysis[512];
    long long comparisons;
} RerouteResult;

void reroute(int n, Edge *edges, int m,
             int fail_u, int fail_v, RerouteResult *rr) {
    rr->comparisons = 0;

    /* Step 1: build MST ignoring the failed edge */
    Edge filtered[MAX_EDGES];
    int fm = 0;
    for (int i = 0; i < m; i++) {
        if (!edges[i].active) continue;
        /* mark the failed edge as excluded */
        if ((edges[i].u == fail_u && edges[i].v == fail_v) ||
            (edges[i].u == fail_v && edges[i].v == fail_u)) continue;
        filtered[fm++] = edges[i];
    }

    qsort(filtered, fm, sizeof(Edge), edge_cmp);

    UnionFind uf;
    uf_init(&uf, n);
    Edge mst[MAX_EDGES];
    int mst_size = 0;

    for (int i = 0; i < fm; i++) {
        rr->comparisons++;
        if (!uf_connected(&uf, filtered[i].u, filtered[i].v)) {
            uf_union(&uf, filtered[i].u, filtered[i].v);
            mst[mst_size++] = filtered[i];
        }
    }
    rr->mst_edges_before = mst_size;

    /* Step 2: check if fail_u and fail_v are still connected via remaining MST */
    if (uf_connected(&uf, fail_u, fail_v)) {
        rr->found = 1;
        /* find the path's max-weight edge as representative */
        int best_w = INT_MAX, best_u = -1, best_v = -1;
        for (int i = 0; i < mst_size; i++) {
            rr->comparisons++;
            if (mst[i].weight < best_w) {
                best_w = mst[i].weight;
                best_u = mst[i].u;
                best_v = mst[i].v;
            }
        }
        rr->u = fail_u; rr->v = fail_v; rr->weight = 0;
        rr->mst_edges_after = mst_size;
        snprintf(rr->analysis, 512,
            "Nodes %d and %d remain connected through %d alternate path(s) "
            "in the MST. The network self-heals — no replacement edge needed. "
            "Existing MST edges cover the connectivity.",
            fail_u, fail_v, mst_size);
    } else {
        /* Step 3: find cheapest non-MST edge bridging the two components */
        int comp_u = uf_find(&uf, fail_u);
        int best_w = INT_MAX, best_eu = -1, best_ev = -1;

        for (int i = 0; i < fm; i++) {
            rr->comparisons++;
            int ru = uf_find(&uf, filtered[i].u);
            int rv = uf_find(&uf, filtered[i].v);
            /* bridge between the two disconnected components */
            if ((ru == comp_u && rv != comp_u) ||
                (rv == comp_u && ru != comp_u)) {
                if (filtered[i].weight < best_w) {
                    best_w = filtered[i].weight;
                    best_eu = filtered[i].u;
                    best_ev = filtered[i].v;
                }
            }
        }

        if (best_eu != -1) {
            rr->found = 1;
            rr->u = best_eu; rr->v = best_ev; rr->weight = best_w;
            rr->mst_edges_after = mst_size + 1;
            snprintf(rr->analysis, 512,
                "Edge (%d↔%d) failed. Network partitioned into two components. "
                "Best replacement: edge (%d↔%d) with latency %d ms. "
                "This is the minimum-weight cross-component edge available.",
                fail_u, fail_v, best_eu, best_ev, best_w);
        } else {
            rr->found = 0;
            rr->u = -1; rr->v = -1; rr->weight = -1;
            rr->mst_edges_after = mst_size;
            snprintf(rr->analysis, 512,
                "Edge (%d↔%d) failed. No alternative path exists — "
                "the network is permanently partitioned at this failure point. "
                "Add more redundant links to improve resilience.",
                fail_u, fail_v);
        }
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
               "\"mst_edges_before\":%d,\"mst_edges_after\":%d,"
               "\"comparisons\":%lld,"
               "\"time_complexity\":\"O(E log E + V)\","
               "\"space_complexity\":\"O(V + E)\","
               "\"analysis\":\"%s\"}",
               rr.found ? "true" : "false",
               fail_u, fail_v,
               rr.u, rr.v, rr.weight,
               rr.mst_edges_before, rr.mst_edges_after,
               rr.comparisons, rr.analysis);
        return 0;
    }

    fprintf(stderr, "{\"error\":\"Unknown command: %s\"}\n", argv[1]);
    return 1;
}