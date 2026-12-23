#include "molecule.h"
#include <tblite.h>

namespace chem {
void validate(const Atoms &a) {
    if (a.size() > capacity)
        throw std::runtime_error("В сцене может быть до 32 атомов");
    for (size_t i = 0; i < a.size(); ++i) {
        const auto &atom = a[i];
        if (atom.type < 0 || atom.type >= int(std::size(elements)))
            throw std::runtime_error("Неизвестный элемент");
        if (!(atom.r.norm() <= 250 && atom.v.norm() <= 1.0))
            throw std::runtime_error("Координаты или скорость вне диапазона");
        for (size_t j = 0; j < i; ++j)
            if ((atom.r - a[j].r).norm() < .32)
                throw std::runtime_error("Ядра слишком близко  ·  минимум 0,32 Å");
    }
}
namespace {
struct Session {
    tblite_error error = tblite_new_error();
    tblite_context context = tblite_new_context();
    tblite_result result = tblite_new_result();
    tblite_structure molecule = nullptr;
    tblite_calculator calc = nullptr;
    ~Session() {
        if (calc)
            tblite_delete_calculator(&calc);
        if (molecule)
            tblite_delete_structure(&molecule);
        tblite_delete_result(&result);
        tblite_delete_context(&context);
        tblite_delete_error(&error);
    }
    void check() {
        char msg[1024] = {};
        const int len = sizeof(msg) - 1;
        if (tblite_check_error(error))
            tblite_get_error(error, msg, &len);
        else if (tblite_check_context(context))
            tblite_get_context_error(context, msg, &len);
        else
            return;
        throw std::runtime_error(std::string("xTB · ") + msg);
    }
};
} // namespace
Result evaluate(const Atoms &a, int model) {
    validate(a);
    if (model != 1 && model != 2)
        throw std::runtime_error("Модель xTB не выбрана");
    Result out;
    if (a.empty())
        return out;
    Session s;
    auto ctx = s.context;
    auto err = s.error;
    auto res = s.result;
    tblite_set_context_verbosity(ctx, 0);
    int n = a.size(), ne = 0;
    double charge = 0;
    std::vector<int> numbers;
    std::vector<double> xyz;
    for (const auto &atom : a) {
        numbers.push_back(atom.z());
        ne += atom.valence();
        for (double x : atom.r.data)
            xyz.push_back(x / bohr);
    }
    int uhf = ne % 2;
    s.molecule = tblite_new_structure(err, n, numbers.data(), xyz.data(), &charge, &uhf, nullptr, nullptr);
    s.check();
    s.calc = model == 2 ? tblite_new_gfn2_calculator(ctx, s.molecule, nullptr)
                        : tblite_new_gfn1_calculator(ctx, s.molecule, nullptr);
    s.check();
    tblite_set_calculator_accuracy(ctx, s.calc, .005);
    tblite_set_calculator_max_iter(ctx, s.calc, 160);
    tblite_set_calculator_save_integrals(ctx, s.calc, 1);
    s.check();
    tblite_get_singlepoint(ctx, s.molecule, s.calc, res);
    s.check();
    int nb = 0, ns = 0;
    tblite_get_result_number_of_spins(err, res, &ns);
    tblite_get_result_number_of_orbitals(err, res, &nb);
    s.check();
    if (ns != 1 || nb <= 0 || nb > capacity * 10)
        throw std::runtime_error("Некорректная размерность орбиталей");
    auto get = [&](auto fn, double *data, int size) {
        fn(err, res, data);
        s.check();
        for (int i = 0; i < size; ++i)
            if (!std::isfinite(data[i]))
                throw std::runtime_error("Электронный расчёт не сошёлся");
    };
    auto read = [&](auto fn, std::vector<double> &data, int count) {
        data.resize(count);
        get(fn, data.data(), count);
    };
    get(tblite_get_result_energy, &out.energy, 1);
    out.energy *= hartree;
    std::vector<double> gradient;
    read(tblite_get_result_gradient, gradient, 3 * n);
    for (int i = 0; i < n; ++i)
        out.forces.push_back(V(gradient[3 * i], gradient[3 * i + 1], gradient[3 * i + 2]) *
                             (-hartree / bohr));
    read(tblite_get_result_charges, out.charges, n);
    // For an odd electron count the second plane holds spin differences.
    read(tblite_get_result_bond_orders, out.orders, 2 * n * n);
    out.orders.resize(n * n);
    get(tblite_get_result_dipole, out.dipole.data.data(), 3);
    out.dipole = out.dipole * debye;
    read(tblite_get_result_orbital_energies, out.levels, nb);
    for (auto &e : out.levels)
        e *= hartree;
    // tblite 0.8 writes two columns of occupations even for restricted calculations.
    read(tblite_get_result_orbital_occupations, out.occ, 2 * nb);
    for (int i = 0; i < nb; ++i)
        out.occ[i] += out.occ[i + nb];
    out.occ.resize(nb);
    read(tblite_get_result_orbital_coefficients, out.coeff, nb * nb);
    read(tblite_get_result_density_matrix, out.P, nb * nb);
    read(tblite_get_result_overlap_matrix, out.overlap, nb * nb);
    out.homo = (ne - 1) / 2;
    return out;
}
} // namespace chem
