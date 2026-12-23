#pragma once
#include "workflow.hpp"
#include <random>
#include <charconv>
namespace layers {
inline fs::path home() {
    return fs::canonical("/proc/self/exe").parent_path().parent_path();
}
inline fs::path samples() {
    if (auto p = std::getenv("AXIOM_SAMPLE_ROOT"))
        return fs::absolute(p);
    return home() / "sample";
}
inline std::array<fs::path, 3> sources(int group) {
    require(group >= 0 && group < 4, "Choose A, B, C or D");
    std::array<fs::path, 3> files;
    for (int k = 0; k < 3; k++)
        files[k] = samples() / "matter" / "paired" / groups[group][k];
    return files;
}
template <class T> T numeric(const std::string &text) {
    T value{};
    auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    require(error == std::errc() && end == text.data() + text.size(), "Invalid numeric option");
    return value;
}
inline u64 randomSeed() {
    std::random_device device;
    return (u64(device()) & 0x7fffffffu) + 1;
}
inline int cli(int argc, char **argv) {
    if (argc == 3 && std::string(argv[2]) == "--help") {
        std::cout
            << R"(./AXIOM --pack96 DIR [--seed N] [--qseed Q] [--field K] [--bath K] [--density R] [--group A|B|C|D] [--glide N]
./AXIOM --pack96 DIR --cells DIR1 DIR2 DIR3
./AXIOM --pack96 DIR --resume
--setup      Только собрать исходные ячейки в каталог опыта
--classical  Остановиться после охлаждения классических центров
--quick      Добавить два квантовых состояния при 21 K и 60 K
--glide N    0–64 попытки совместного смещения за проход при 9 K (по умолчанию 0)
По умолчанию программа продолжит до 4,2 K при одной атмосфере.
Используйте новый каталог. Для повтора с готовыми параметрами укажите --resume.
Выбор ячеек --cells требует три разных каталога с origin/feed, включая emission.csv.
)";
        return 0;
    }
    require(argc >= 3, "Укажите новый каталог. Подробности в --pack96 --help");
    auto root = fs::absolute(argv[2]);
    bool resume = false, modified = false;
    int last = P4;
    Plan p{};
    p.seed = randomSeed();
    std::array<fs::path, 3> inputs;
    bool chosen = false;
    for (int i = 3; i < argc; i++) {
        const std::string key = argv[i];
        if (key == "--resume") {
            resume = true;
            continue;
        }
        if (key == "--classical" || key == "--quick" || key == "--setup") {
            require(last == P4, "Select one stop condition");
            last = key == "--classical" ? Quench : key == "--quick" ? Hot : Feed;
            continue;
        }
        modified = true;
        require(++i < argc, "Missing option value");
        std::string v = argv[i];
        if (key == "--field")
            p.field = numeric<double>(v);
        else if (key == "--bath")
            p.temperature = numeric<double>(v);
        else if (key == "--density")
            p.density = numeric<double>(v);
        else if (key == "--seed")
            p.seed = numeric<u64>(v);
        else if (key == "--glide")
            p.glide = numeric<int>(v);
        else if (key == "--qseed")
            p.quantumSeed = numeric<u64>(v);
        else if (key == "--group") {
            require(!chosen && v.size() == 1 && v[0] >= 'A' && v[0] <= 'D', "Choose one group A..D");
            p.group = v[0] - 'A';
            chosen = true;
        } else if (key == "--cells") {
            require(!chosen && i + 2 < argc, "Choose three source folders");
            inputs = {v, argv[i + 1], argv[i + 2]};
            i += 2;
            p.group = 4;
            chosen = true;
        } else
            throw std::invalid_argument("Unknown option " + key);
    }
    if (resume) {
        require(!modified && last != Feed, "Resume uses the original parameters");
        Lock lock(root);
        p = getPlan(root);
        if (fs::is_regular_file(root / "summary.json")) {
            require(readSmall(root / "summary.json") == results(root) &&
                        readSmall(root / "medium.axv") == medium(measure(root)),
                    "Saved summary differs from path snapshots");
            std::cout << readSmall(root / "summary.json");
            return 0;
        }
        if (last == Quench && fs::exists(root / "quantum.axp"))
            return 0;
        simulate(root, p, last);
    } else {
        p.validate();
        if (p.group != 4)
            inputs = sources(p.group);
        (void)combine(inputs);
        require(fs::create_directories(root), "Выберите новый каталог или укажите --resume");
        Lock lock(root);
        initialize(root, p, inputs);
        if (last == Feed)
            return 0;
        simulate(root, p, last);
    }
    return 0;
}
} // namespace layers
