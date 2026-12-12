#include <Preferences.h>

// Restauracion de parametros guardados en NVS.
// La confirmacion evita borrar valores por una pulsacion accidental.
static bool confirmarRestauracion(const char* texto) {
  const char* const op[]={"CONFIRMAR","CANCELAR"};
  int n=menuLista(texto,op,2);
  return n==0;
}

static void restaurarNamespace(const char* espacio) {
  Preferences p;
  if (p.begin(espacio,false)) {
    p.clear();
    p.end();
  }
}

void menuRestaurar() {
  const char* const op[]={"CONFIG. ORIGINAL","CALIBRACIONES","TODO","VOLVER"};
  int n=menuLista("RESTAURAR AJUSTES",op,4);
  if (n==3) return;

  if (n==0) {
    if (!confirmarRestauracion("RESTAURAR CONFIG?")) return;
    restaurarNamespace("probador");
    mensaje("CONFIGURACION", "VALORES ORIGINALES");
  } else if (n==1) {
    if (!confirmarRestauracion("BORRAR CALIBRAC?")) return;
    restaurarNamespace("analogv4");
    mensaje("CALIBRACIONES", "RESTAURADAS");
  } else if (n==2) {
    if (!confirmarRestauracion("RESTAURAR TODO?")) return;
    restaurarNamespace("probador");
    restaurarNamespace("analogv4");
    // La red Wi-Fi se conserva para no perder el acceso al panel.
    mensaje("RESTAURACION", "COMPLETADA");
  }
  ESP.restart();
}
