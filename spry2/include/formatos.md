# Contratos de formato entre fases del SPL (Spry 1.0)

Este documento define los formatos de archivo que conectan las fases. Cada fase
es un ejecutable independiente y solo depende de estos contratos, nunca del
código interno de otra fase.

```
  .spry  --[A: preprocesador]-->  .spp
  .spp   --[D: léxico compilador]--> (tokens, análisis)   [demostración de fase D]
  .asm   --[B: ensamblador]----->  .obj
  .obj   --[C: enlazador-cargador]--> .img
  .img   --[E: emulador]--------> ejecución
```

> Nota: en esta primera fase del proyecto el compilador completo (que produciría
> `.asm` a partir del lenguaje de alto nivel) todavía no se construye; solo su
> MÓDULO DE ANÁLISIS LÉXICO (fase D). Por eso el ensamblador toma `.asm` escrito
> a mano o generado, siguiendo el repertorio de 42 instrucciones de Spry 1.0.

## Formato del archivo objeto relocalizable (.obj)

Archivo de TEXTO plano, legible, con secciones marcadas. Una sección por bloque.
Las direcciones y valores en hexadecimal sin prefijo salvo que se indique.

```
SPRYOBJ v1
.header
  name   <nombre_modulo>
  size   <N_bytes_totales_de_codigo>
  entry  <offset_PC_relativo_en_hex_12b>
  relocs <cantidad_de_entradas_de_relocalizacion>
.code
  <offset_rel_hex>  <longitud_bytes>  <hex_instruccion>  ; <texto_fuente>
  ...
.symbols
  <etiqueta>  <offset_rel_hex>
  ...
.reloc
  <offset_rel_del_campo_dir>  <tipo: F5|F6>  <etiqueta_o_dir>
  ...
.end
```

- `offset_rel`: desplazamiento en bytes desde el inicio del módulo (0 relativo).
- `hex_instruccion`: la instrucción codificada, en hex, alineada a bytes según
  su formato (F1=2, F2=3, F6=4 (3.5 redondeado a 4 para empaquetado), F3=4,
  F5=5 (4.5->5), F4=5 (4.5->5) bytes). Para simplicidad del emulador cada
  instrucción se empaqueta a un número entero de bytes.
- `.reloc` lista cada campo de dirección de 12 bits que el enlazador debe
  recalcular como (dir_rel + D_base) mod 4096. Corresponde a Formato 5 (acceso
  a memoria) y Formato 6 (saltos), según la Guía Técnica sección 7.

## Longitud de instrucción en bytes (empaquetado del emulador)

| Formato | Bits lógicos | Bytes empaquetados |
|---------|--------------|--------------------|
| F1 NOP        | 16 | 2 |
| F2 1-registro | 24 | 3 |
| F6 salto      | 28 | 4 |
| F3 ALU/3reg   | 32 | 4 |
| F5 mem directa| 36 | 5 |
| F4 inmediato  | 40 | 5 |

La instrucción se almacena en big-endian dentro de sus bytes empaquetados.

## Formato de la imagen de memoria (.img)

Archivo de TEXTO que representa el contenido de la RAM ya relocalizada, listo
para que el emulador la cargue tal cual.

```
SPRYIMG v1
base   <D_base_hex_12b>
entry  <PC_inicial_hex_12b_absoluto>
size   <N_bytes>
.ram
  <dir_fisica_hex_12b>  <byte_hex_2>
  ...
.end
```

Cada línea de `.ram` es un byte físico de la RAM en su dirección absoluta.
El emulador inicializa SP=0xFFF, FR=0x00, PC=entry y arranca el ciclo Fetch.
