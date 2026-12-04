// Escenario de DEMOSTRACION para warehouse_preview. Estrictamente secuencial:
// sin hilos, sin locks, sin relojes. Cada step() avanza un paso discreto en el
// que los robots actuan en orden de ID. NO es el motor del proyecto (fase 2);
// solo produce snapshots plausibles y deterministas para validar la GUI.
// En fase 2 se conserva unicamente como fixture de pruebas.
#pragma once

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "warehouse/contracts.hpp"

namespace warehouse::presentation {

class PreviewScenario {
public:
    explicit PreviewScenario(Config config);

    void step();                       // un paso discreto (stepMs simulados)
    Snapshot snapshot() const;         // running/paused los fija PreviewSource
    std::uint64_t steps() const { return steps_; }
    const Config& config() const { return config_; }

    // Bateria minima que se exige al aceptar un pedido, ademas del coste de
    // ruta pickup -> entrega -> estacion de carga.
    static constexpr int kBatteryMargin = 6;

private:
    struct Robot {
        RobotView view;
        RobotState phase{RobotState::Idle};   // tarea en curso (Waiting la oculta)
        Cell goal{};
        int chargeLeft{0};                    // pasos de recarga restantes
        int waitSteps{0};                     // pasos consecutivos bloqueado
        std::string sku;                      // SKU del pedido en curso
    };

    void act(Robot& r);
    void decide(Robot& r);
    void moveOrWait(Robot& r);
    void arrive(Robot& r);
    bool planTo(Robot& r, Cell goal, RobotState phase);
    bool occupied(Cell c, int exceptId) const;
    std::vector<Cell> othersPositions(int exceptId) const;
    Product* productFor(const std::string& sku);
    int routeCost(Cell from, Cell to) const;   // -1 si imposible

    Config config_;
    std::vector<Product> inventory_;
    std::vector<Robot> robots_;
    std::deque<Order> queue_;
    std::uint64_t completed_{0}, rejected_{0}, moves_{0}, blockedMoves_{0};
    std::uint64_t steps_{0};
};

} // namespace warehouse::presentation
