template <int N>
struct Bomb {
    Bomb<N - 1> a;
    Bomb<N - 1> b;
};

template <>
struct Bomb<0> {};

Bomb<100> x;

int main() {
    return 0;
}
