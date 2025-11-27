// Mini C Interpreter テストプログラム

// フィボナッチ数を計算
int fib(int n) {
    if (n <= 1) {
        return n;
    }
    return fib(n - 1) + fib(n - 2);
}

// 階乗を計算
int factorial(int n) {
    if (n <= 1) {
        return 1;
    }
    return n * factorial(n - 1);
}

// 1からnまでの和
int sum(int n) {
    int total;
    int i;
    total = 0;
    i = 1;
    while (i <= n) {
        total = total + i;
        i = i + 1;
    }
    return total;
}

// 最大公約数 (GCD)
int gcd(int a, int b) {
    while (b != 0) {
        int temp;
        temp = b;
        b = a % b;
        a = temp;
    }
    return a;
}

// 素数判定
int is_prime(int n) {
    if (n < 2) {
        return 0;
    }
    int i;
    i = 2;
    while (i * i <= n) {
        if (n % i == 0) {
            return 0;
        }
        i = i + 1;
    }
    return 1;
}

// メイン関数
int main() {
    // フィボナッチ数列 (0から10まで)
    print(100);  // セパレータ
    int i;
    i = 0;
    while (i <= 10) {
        print(fib(i));
        i = i + 1;
    }

    // 階乗 (0から7まで)
    print(200);  // セパレータ
    i = 0;
    while (i <= 7) {
        print(factorial(i));
        i = i + 1;
    }

    // 1から10までの和
    print(300);  // セパレータ
    print(sum(10));

    // GCDテスト
    print(400);  // セパレータ
    print(gcd(48, 18));
    print(gcd(100, 35));

    // 素数判定
    print(500);  // セパレータ
    i = 1;
    while (i <= 20) {
        if (is_prime(i)) {
            print(i);
        }
        i = i + 1;
    }

    // 算術・論理演算テスト
    print(600);  // セパレータ
    int a;
    int b;
    a = 10;
    b = 3;
    print(a + b);   // 13
    print(a - b);   // 7
    print(a * b);   // 30
    print(a / b);   // 3
    print(a % b);   // 1
    print(a < b);   // 0
    print(a > b);   // 1
    print(a == b);  // 0
    print(a != b);  // 1

    // 論理演算
    print(700);  // セパレータ
    print(1 && 1);  // 1
    print(1 && 0);  // 0
    print(0 || 1);  // 1
    print(0 || 0);  // 0
    print(!0);      // 1
    print(!1);      // 0

    return 0;
}
