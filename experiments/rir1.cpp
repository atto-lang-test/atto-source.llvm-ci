// Standalone build-time native source emission. No guest interpreter.
#include <array>
#include <iostream>
#include <string_view>

struct Step {char op, dst, src;};

static void emit(Step step) {
    const auto [op, i, j] = step;
    if (op == 'w') {
        std::cout << "{uint64_t t=r[" << i << "];r[" << i << "]=r[" << j
                  << "];r[" << j << "]=t;}\n";
    } else {
        const char sign = op == 'a' ? '+' : op == 's' ? '-' : '^';
        std::cout << "r[" << i << "]" << sign << "=r[" << j << "];\n";
    }
}

int main() {
    std::array<Step,256> program{};
    char header[5];
    if (!std::cin.read(header,5) || std::string_view(header,5)!="RIR1\n") return 1;
    size_t n=0;
    while (std::cin.peek()!=std::char_traits<char>::eof()) {
        char line[4];
        if (n==program.size() || !std::cin.read(line,4) || line[3]!='\n' ||
            std::string_view("asxw").find(line[0])==std::string_view::npos ||
            line[1]<'0' || line[1]>'3' || line[2]<'0' || line[2]>'3' || line[1]==line[2])
            return 1;
        program[n++]={line[0],line[1],line[2]};
    }
    if (!n || std::cin.bad() || !std::cin.eof()) return 1;
    std::cout << "#include <stdint.h>\nvoid forward(uint64_t r[4]){\n";
    for (size_t i=0;i<n;i++) emit(program[i]);
    std::cout << "}\nvoid inverse(uint64_t r[4]){\n";
    while (n) {
        Step s=program[--n];
        if (s.op=='a') s.op='s';
        else if (s.op=='s') s.op='a';
        emit(s);
    }
    std::cout << "}\n" << std::flush;
    return std::cout.good() ? 0 : 1;
}
