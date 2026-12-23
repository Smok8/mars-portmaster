/* Witch Blast v1.2: la libstdc++ estatica de jammy referencia el
 * alias interno de glibc __frexpl, que ni libc.so.6 ni libm.so.6
 * exportan (solo exportan frexpl). Con lazy binding el fallo no
 * salia al arrancar: Smok entro en partida en la RG y el juego
 * murio con "symbol lookup error: undefined symbol: __frexpl"
 * (exit 127) al tocar el stick izquierdo, primer camino que llama
 * a esa funcion. Definimos el alias aqui, delegando en frexpl. */
#include <math.h>

long double __frexpl(long double x, int *exp)
{
    return frexpl(x, exp);
}
