#include <iostream>

int main() {
    int n;
    if (!(std::cin >> n)) return 0;
    if (n & 1) std::cout << "NO\n";
    else std::cout << "YES\n";
    return 0;
}
