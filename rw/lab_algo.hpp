// Member 3: deadlock algorithms used by the checker and by lab processes.
//   A: wait-for-graph cycle detection (DFS)
//   B: Banker's safety algorithm (deadlock avoidance)
// Matrices are flat, row-major: m[p * nr + r].
#pragma once
#include <vector>
#include <algorithm>
#include <functional>

namespace lab {

// finds one cycle in the wait-for graph (adj[u*n+v] = 1 means u waits for v).
// Returns the cycle length (0 = no cycle); the cycle's vertices are written to cyc.
inline int wfg_find_cycle(int n, const unsigned char *adj, int *cyc) {
    std::vector<int> color(n, 0), parent(n, -1);     // 0 white, 1 grey (on stack), 2 black
    int clen = 0;
    // recursive DFS written as a lambda
    std::function<bool(int)> dfs = [&](int u) -> bool {
        color[u] = 1;
        for (int v = 0; v < n; v++) {
            if (!adj[u * n + v]) continue;
            if (color[v] == 1) {                        // back edge -> cycle v .. u
                std::vector<int> c{u};
                for (int x = u; x != v && (int)c.size() < n;) { x = parent[x]; c.push_back(x); }
                std::reverse(c.begin(), c.end());
                clen = (int)c.size();
                std::copy(c.begin(), c.end(), cyc);
                return true;
            }
            if (color[v] == 0) { parent[v] = u; if (dfs(v)) return true; }
        }
        color[u] = 2;
        return false;
    };
    for (int s = 0; s < n && !clen; s++) if (color[s] == 0) dfs(s);
    return clen;
}

// Banker's safety check, need = max - alloc. Returns true if safe; seq gets a safe order.
inline bool banker_safe(int np, int nr, const int *avail, const int *maxc, const int *alloc, int *seq) {
    std::vector<int> work(avail, avail + nr);
    std::vector<bool> fin(np, false);
    int done = 0;
    bool progress = true;
    while (progress) {
        progress = false;
        for (int p = 0; p < np; p++) {
            if (fin[p]) continue;
            bool ok = true;
            for (int r = 0; r < nr; r++) if (maxc[p * nr + r] - alloc[p * nr + r] > work[r]) { ok = false; break; }
            if (ok) {
                for (int r = 0; r < nr; r++) work[r] += alloc[p * nr + r];
                fin[p] = true;
                if (seq) seq[done] = p;
                done++;
                progress = true;
            }
        }
    }
    return done == np;
}

} // namespace lab
