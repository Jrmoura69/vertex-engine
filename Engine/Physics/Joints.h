#pragma once

#include "../Math/Vector3.h"

#include <string>
#include <vector>

namespace Vertex
{
    /*
        JUNTA: prende este objeto a outro (ou ao mundo).
        Precisa de colisor e corpo (pelo menos um dos dois Dynamic) e da
        fisica Jolt (a fisica simples ignora juntas).

            JointSettings j;
            j.type = JointType::Hinge;     // porta
            j.target = "Batente";          // "" = preso no mundo
            j.anchor = Vector3(-0.5f, 0, 0); // dobradica na borda esquerda (local)
            j.axis = Vector3(0, 1, 0);       // gira em volta do eixo Y
            porta.SetJoint(j);
    */
    enum class JointType
    {
        Fixed,    // solda: anda junto, sem folga
        Hinge,    // dobradica: porta, roda, gangorra (gira num eixo)
        Point,    // bola: gira para todo lado (pendulo, corrente)
        Distance, // corda/corrente: distancia entre minDistance e maxDistance
        Spring,   // mola: como a corda, mas elastica (springFrequency)
        Slider    // trilho: anda so ao longo do eixo (elevador, gaveta)
    };

    struct JointSettings
    {
        JointType type = JointType::Hinge;

        std::string target;                          // nome do outro objeto ("" = mundo)
        Vector3 anchor = Vector3(0.0f, 0.0f, 0.0f);  // ponto da junta (local deste objeto)
        Vector3 targetAnchor = Vector3(0.0f, 0.0f, 0.0f); // corda/mola: ponto no outro (local dele)
        Vector3 axis = Vector3(0.0f, 1.0f, 0.0f);    // dobradica/trilho (local deste objeto)

        // Limites: dobradica em graus, trilho em metros.
        bool limits = false;
        float minLimit = -45.0f;
        float maxLimit = 45.0f;

        // Corda e mola (metros). -1 = a distancia de quando comecou.
        float minDistance = -1.0f;
        float maxDistance = -1.0f;

        // Mola: quantas oscilacoes por segundo (0 = rigida) e amortecimento (0 a 1).
        float springFrequency = 2.0f;
        float springDamping = 0.3f;

        // Motor (dobradica: graus/s; trilho: m/s).
        bool motor = false;
        float motorSpeed = 90.0f;
        float motorForce = 500.0f;    // torque (Nm) ou forca (N) maxima
    };

    /*
        VEICULO (carro de 4 rodas) usando o veiculo da Jolt. Ligue num objeto
        com colisor caixa e corpo Dynamic (~1000 kg). Rodas: objetos (de
        preferencia cilindros) cujos nomes vao em wheelObjects, na ordem
        frente-esquerda, frente-direita, tras-esquerda, tras-direita.

            carro.GetVehicle().throttle = 1;   // acelera (scripts: obj.vehicleThrottle)
            carro.GetVehicle().steering = -1;  // esquerda
    */
    struct VehicleSettings
    {
        float wheelRadius = 0.4f;
        float wheelWidth = 0.3f;
        float suspensionLength = 0.35f;     // curso da suspensao (m)
        float suspensionFrequency = 1.6f;   // dureza (oscilacoes por segundo)
        float suspensionDamping = 0.5f;

        float engineTorque = 600.0f;        // Nm
        float maxRpm = 6000.0f;
        float maxSteerAngle = 30.0f;        // graus
        float brakeTorque = 2000.0f;        // Nm
        bool fourWheelDrive = false;        // false = tracao traseira

        // Onde ficam as rodas (local do carro). Vazio = cantos de baixo do colisor.
        std::vector<Vector3> wheelPositions;
        std::vector<std::string> wheelObjects;

        // ---- Comandos (o script muda todo frame) ----
        float throttle = 0.0f;   // -1 (re) a 1 (acelera)
        float steering = 0.0f;   // -1 (esquerda) a 1 (direita)
        float brake = 0.0f;      // 0 a 1
        float handBrake = 0.0f;  // 0 a 1

        // ---- Leitura (a fisica preenche) ----
        float speed = 0.0f;      // km/h (para frente positivo)
        float rpm = 0.0f;
        int gear = 0;
    };
}
