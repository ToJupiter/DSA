#include <bits/stdc++.h>

using namespace std;

int main() {
    ios::sync_with_stdio(false);
    cin.tie(nullptr);
    
    long long a,b,t,m,n; cin >> t;
    while (t--) {
        cin >> a >> b;
        m = (a >= b) ? a : b;
        n = (m == a) ? b : a;
        
        if ((a + b) % 3 == 0 && m <= 2 * n) {
            cout << "YES" << endl;
            continue;
        }

        else cout << "NO" << endl;
    }
}
