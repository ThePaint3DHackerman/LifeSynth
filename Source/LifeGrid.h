#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <random>

namespace lifesynth {

constexpr int DISP_W = 16; // 16 sequencer steps (1 bar of 16th notes)
constexpr int DISP_H = 12; // 12 pitch rows
constexpr char DEAD  = '.';
constexpr char ALIVE = 'O';

using Grid2D = char[DISP_H][DISP_W];

class LifeEngine {
public:
    Grid2D grid {};
    int population = 0;
    int generation = 0;

    LifeEngine() {
        loadPattern(0); // Start with a musical Glider + Blinker combo
    }

    // --- Friend's Game of Life core implementation ---
    int neighbour(Grid2D gp, int nx, int ny) const noexcept {
        if ((nx >= 0) && (nx < DISP_W) && (ny >= 0) && (ny < DISP_H)) {
            if (gp[ny][nx] != DEAD) return 1;
            else return 0;
        } else return 0;
    }

    void updateGrid(Grid2D gp) noexcept {
        Grid2D newGrid;
        int nx = 0;
        int ny = 0;
        (void)nx;
        (void)ny;
        int neighbs;
        for (int x = 0; x < DISP_W; x++) {
            for (int y = 0; y < DISP_H; y++) {
                neighbs = 0;
                neighbs += neighbour(gp, x + 1, y);
                neighbs += neighbour(gp, x - 1, y);
                neighbs += neighbour(gp, x, y + 1);
                neighbs += neighbour(gp, x, y - 1);
                neighbs += neighbour(gp, x + 1, y + 1);
                neighbs += neighbour(gp, x + 1, y - 1);
                neighbs += neighbour(gp, x - 1, y + 1);
                neighbs += neighbour(gp, x - 1, y - 1);
                if (neighbs < 2) {
                    newGrid[y][x] = DEAD;
                } else if (neighbs > 3) {
                    newGrid[y][x] = DEAD;
                } else if (neighbs == 3) {
                    newGrid[y][x] = 'O';
                } else {
                    newGrid[y][x] = gp[y][x];
                }
            }
        }
        population = 0;
        for (int i = 0; i < DISP_H; i++) {
            for (int j = 0; j < DISP_W; j++) {
                gp[i][j] = newGrid[i][j];
                if (gp[i][j] == ALIVE) population++;
            }
        }
        generation++;
    }
    // -------------------------------------------------

    void step() noexcept {
        updateGrid(grid);
    }

    void clear() noexcept {
        for (int y = 0; y < DISP_H; ++y)
            for (int x = 0; x < DISP_W; ++x)
                grid[y][x] = DEAD;
        population = 0;
        generation = 0;
    }

    void recountPopulation() noexcept {
        population = 0;
        for (int y = 0; y < DISP_H; ++y)
            for (int x = 0; x < DISP_W; ++x)
                if (grid[y][x] == ALIVE) ++population;
    }

    void setCell(int x, int y, bool alive) noexcept {
        if (x >= 0 && x < DISP_W && y >= 0 && y < DISP_H) {
            grid[y][x] = alive ? ALIVE : DEAD;
            recountPopulation();
        }
    }

    bool isAlive(int x, int y) const noexcept {
        if (x >= 0 && x < DISP_W && y >= 0 && y < DISP_H)
            return grid[y][x] == ALIVE;
        return false;
    }

    void randomize(float density = 0.28f, uint32_t seed = 0) noexcept {
        clear();
        std::mt19937 rng(seed != 0 ? seed : std::random_device{}());
        std::uniform_real_distribution<float> dist(0.0f, 1.0f);
        for (int y = 0; y < DISP_H; ++y) {
            for (int x = 0; x < DISP_W; ++x) {
                if (dist(rng) < density)
                    grid[y][x] = ALIVE;
            }
        }
        recountPopulation();
    }

    void loadPattern(int index) noexcept {
        clear();
        auto put = [&](int x, int y) {
            if (x >= 0 && x < DISP_W && y >= 0 && y < DISP_H)
                grid[y][x] = ALIVE;
        };

        switch (index) {
            case 0: // Glider + Oscillator
                put(1, 2); put(2, 3); put(0, 4); put(1, 4); put(2, 4);
                put(9, 5); put(10, 5); put(11, 5);
                put(12, 8); put(13, 8); put(12, 9); put(13, 9);
                break;

            case 1: // R-Pentomino (chaotic long evolution)
                put(7, 4); put(8, 4);
                put(6, 5); put(7, 5);
                put(7, 6);
                break;

            case 2: // Lightweight Spaceship (LWSS)
                put(2, 4); put(5, 4);
                put(6, 5);
                put(2, 6); put(6, 6);
                put(3, 7); put(4, 7); put(5, 7); put(6, 7);
                break;

            case 3: // Toads & Beacons (rhythmic pulse)
                put(2, 3); put(3, 3); put(4, 3);
                put(1, 4); put(2, 4); put(3, 4);
                put(9, 2); put(10, 2); put(9, 3);
                put(12, 4); put(11, 5); put(12, 5);
                put(5, 8); put(6, 8); put(7, 8);
                break;

            case 4: // Pentadecathlon (period-15 oscillator)
                for (int x = 3; x <= 12; ++x) {
                    if (x == 5 || x == 10) {
                        put(x, 5);
                        put(x, 7);
                    } else {
                        put(x, 6);
                    }
                }
                break;

            case 5: // Acorn (explosive melodic bloom)
                put(5, 5);
                put(7, 6);
                put(4, 7); put(5, 7); put(8, 7); put(9, 7); put(10, 7);
                break;

            default:
                randomize(0.28f);
                return;
        }
        recountPopulation();
    }

    // Pack 16x12 grid into 12 x uint16_t bitmasks for lock-free UI snapshots
    std::array<uint16_t, DISP_H> packRows() const noexcept {
        std::array<uint16_t, DISP_H> rows {};
        for (int y = 0; y < DISP_H; ++y) {
            uint16_t mask = 0;
            for (int x = 0; x < DISP_W; ++x) {
                if (grid[y][x] == ALIVE)
                    mask |= static_cast<uint16_t>(1u << x);
            }
            rows[static_cast<size_t>(y)] = mask;
        }
        return rows;
    }
};

} // namespace lifesynth
