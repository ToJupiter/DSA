#include <bits/stdc++.h>

using namespace std;

int main() {
    string input; cin >> input;
    long long alphabet[26] = {0};
    long long odd_count = 0, odd_index = -1;
    string output_string;

    for (long long i = 0; i < input.length(); i++) {
        alphabet[input[i] - 'A'] += 1;
    }

    for (int i = 0; i < 26; i++) {
        if (alphabet[i] % 2 != 0) {
            odd_count += 1;
            odd_index = i;
        }
    }

    if (odd_count > 1) {
        cout << "NO SOLUTION" << endl;
        return 0;
    }

    for (int i = 0; i < 26; i++) {
        char push_back_char = i + 'A';
        long long number_of_pushes = alphabet[i] / 2;
        output_string.append(number_of_pushes, push_back_char);
    }

    if (odd_count == 1) {
        int odd_push_back = odd_index + 'A';
        output_string.push_back(static_cast<char>(odd_push_back));
    }

    for (int i = 25; i >= 0; i--) {
        char push_back_char = i + 'A';
        long long number_of_pushes = alphabet[i] / 2;
        output_string.append(number_of_pushes, push_back_char);
    }

    cout << output_string << endl;
}