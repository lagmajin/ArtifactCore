#include <vector>
#include <algorithm>
#include <cassert>
import Physics.SandSim2D;

int main() {
    using M = ArtifactCore::SandMaterial;
    using ArtifactCore::SandSim2D;
    SandSim2D column(1, 2);
    column.setCell(0, 0, M::Sand);
    column.setCell(0, 1, M::Water);
    column.update();
    assert(column.getCell(0, 0) == M::Water);
    assert(column.getCell(0, 1) == M::Sand);

    for (unsigned seed = 0; seed < 32; ++seed) {
        SandSim2D sim(64, 48);
        sim.setRandomSeed(seed);
        sim.fillRect(0, 28, 64, 20, M::Water);
        sim.fillRect(20, 0, 24, 16, M::Sand);
        SandSim2D batch = sim;
        for (int i = 0; i < 200; ++i) {
            sim.update();
            const auto& cells = sim.grid();
            assert(std::count(cells.begin(), cells.end(), M::Sand) == 384);
            assert(std::count(cells.begin(), cells.end(), M::Water) == 1280);
        }
        batch.update(200);
        assert(sim.grid() == batch.grid());
    }
}
