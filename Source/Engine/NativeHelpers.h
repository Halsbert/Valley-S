#pragma once

// Utilidades del sistema (UI/NativeWindows.cpp, sin cabeceras de JUCE): prioridad, CPU, memoria,
// informe de fallos y guardia de plugins externos.

#include <string>

namespace valley
{
    /** 0 normal · 1 y 2 alta (Windows; nunca la clase «tiempo real» del sistema). */
    void nativeSetProcessPriority (int level);

    /** Tiempo de CPU (usuario + sistema) gastado por todo el proceso, en segundos. */
    double nativeProcessCpuSeconds();

    /** Memoria que ocupa el proceso (conjunto de trabajo), en MB. */
    double nativeProcessMemoryMB();

    /** Llama a fn(ctx). Si dentro hay un fallo grave (acceso inválido, instrucción ilegal, división
        por cero, desbordamiento de pila…), no cierra el programa: devuelve el código del fallo.
        Devuelve 0 si fue bien. Solo protege de verdad en Windows (en el resto llama sin más). */
    unsigned int nativeGuardedCall (void (*fn) (void*), void* ctx);
    bool nativeCanGuard();

    /** Texto con el fallo: código, módulo donde ocurrió (Valley S. o un plugin) y pila de llamadas
        con nombres de funciones. exceptionInfo es lo que da el manejador de fallos de JUCE.
        Vacío si no se puede (entonces se usa la pila de JUCE). */
    std::string nativeDescribeCrash (void* exceptionInfo);

    /** Se apunta el hilo principal al arrancar (para decir en qué hilo fue el fallo). */
    void nativeMarkMainThread();

    /** Pila de llamadas de todos los hilos del proceso (menos el que llama). Para diagnosticar cuelgues:
        se usa cuando algo lleva segundos parado. Solo en Windows (en el resto, vacío). */
    std::string nativeDescribeAllThreads();
}
