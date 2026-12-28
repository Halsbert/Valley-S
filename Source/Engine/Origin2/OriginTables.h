#pragma once

#include <array>
#include <memory>
#include <string>
#include <vector>

/*
    Tablas de onda. Cada ciclo se guarda en once versiones, cada una con la mitad de armónicos que la anterior: al tocar se lee
    la que llega justo por encima de 24 kHz, así que no falta brillo y nada se dobla hacia lo audible. Sin JUCE.
*/
namespace valley::origin2
{
    /** Interpolador de cuatro puntos hecho para estas tablas: con ocho muestras o más por armónico, lo que inventa queda 81 dB por debajo
        (una cúbica corriente, 44). A cambio apaga un poco los agudos, y por eso las tablas se guardan con esos agudos ya subidos (boost).
        Los números minimizan las imágenes hasta 0,14 ciclos por muestra. x va de −0,5 a 0,5, medido desde el punto medio. */
    namespace reader
    {
        inline constexpr float near4[] = { 0.478072518f, 0.608230454f, -0.253315038f, -0.486499868f }, far4[] = { 0.021927418f, 0.130698567f, 0.253315801f, 0.162442706f };
        /** Lo que hay que subir una frecuencia (en ciclos por muestra) para que al leer quede como estaba. */
        constexpr double boost (double f)               { const double g = f * f; return 1.0 + g * (6.68655447 + g * (24.75214001 + g * 72.36247913)); }
    }

    struct Table
    {
        static constexpr int cycleSize = 2048, numLevels = 11, guard = 4, maxFrames = 256;
        static constexpr int bits (int level)           { constexpr int b[numLevels] = { 13, 12, 11, 10, 9, 8, 8, 8, 8, 8, 8 }; return b[level]; }
        static constexpr int harmonics (int level)      { return level == 0 ? 1023 : 1024 >> level; }

        std::string id, name;
        int frames = 0;

        /** El ciclo de una versión. Antes del primer punto y después del último siguen los que tocan (para interpolar). */
        const float* frame (int level, int index) const
        {
            return data.data() + start[(size_t) level] + (size_t) index * (size_t) ((1 << bits (level)) + guard) + 1;
        }
        /** La versión para esa frecuencia: la primera que no pasa de 48 kHz. */
        static int levelFor (float hz)
        {
            int level = 0;
            for (float top = 1024.0f * hz; top > 48000.0f && level < numLevels - 1; top *= 0.5f) ++level;
            return level;
        }

        /** Ciclos de cycleSize muestras. Quita la continua e iguala el volumen entre ciclos. */
        static std::unique_ptr<Table> make (std::string id, std::string name, const std::vector<std::vector<float>>& cycles);

        std::vector<float> data;
        std::array<size_t, numLevels> start {};

    private:
        friend struct Factory;
        struct Spectrum { std::vector<double> re, im; };        // armónicos del 1 al 1023
        static std::unique_ptr<Table> fromSpectra (std::string id, std::string name, std::vector<Spectrum>&, bool keepFundamental);
    };

    /** Las tablas de fábrica, hechas con cuentas propias. Cada una se calcula la primera vez que se pide y se queda para siempre. */
    struct Factory
    {
        static int count();
        static const char* id (int index);
        static const char* name (int index);
        static int indexOf (const std::string& id);             // −1 si no está
        static std::shared_ptr<const Table> get (int index);    // no llamar desde el hilo de audio
        static bool isReady (int index);                        // no espera a nadie
    };
}
