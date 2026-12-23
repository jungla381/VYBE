#pragma once
#include <atomic>
#include <vector>

// Afinación sobre la línea de tiempo del DAW: 10 minutos en pasos de 10 ms.
// Memoria fija y atómica: el hilo de audio y la interfaz la usan sin bloqueos.
struct GraphData
{
    static constexpr double kStep = 0.01;
    static constexpr int kSlots = 60000;

    std::vector<std::atomic<float>> detected, edited;    // nota MIDI, <0 = vacío
    std::atomic<int> length { 0 };

    GraphData() : detected (kSlots), edited (kSlots) { clear(); }

    void clear()
    {
        for (auto& v : detected) v.store (-1.0f, std::memory_order_relaxed);
        for (auto& v : edited)   v.store (-1.0f, std::memory_order_relaxed);
        length = 0;
    }
    static int slotFor (double seconds) { return seconds < 0.0 ? -1 : (int) (seconds / kStep); }
};
