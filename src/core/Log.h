#pragma once

namespace skald {

// Mensajes de registro con formato printf. Van a stderr y, si se ha indicado, también a un archivo
// (en la Vita no hay consola: ux0:data/skald/skald.log).
// OJO: la libc de la Vita NO entiende %zu ni %lld; un formato no admitido desalinea los argumentos y puede
// cerrar el programa (pasó en la Fase 4). Convertir a unsigned/int y usar %u / %d.
void setLogFile(const char* path);
void logInfo(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void logError(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

}  // namespace skald
