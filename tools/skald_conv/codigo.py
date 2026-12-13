"""Extracción de tablas que el juego tiene escritas dentro de su código (no en los archivos de datos).

Para no meter código del juego en el repositorio, las tablas se leen de la DLL de la copia del jugador
(SKALDAssembly.dll) interpretando el bytecode .NET (IL) de los métodos que las construyen:

- FrameOffsetControl: dónde va cada parte del "muñeco por piezas" (piernas, torso, cabeza…) en cada
  fotograma de animación.
- C64Color: los colores "marcador" (SWAP_*) que las imágenes de personajes usan para la piel, el pelo, la ropa…
  y que el juego sustituye por los colores del aspecto de cada personaje.

El intérprete solo entiende las instrucciones que usan esos métodos (números, campos estáticos, crear objetos,
listas y llamadas a Add); si el juego cambiara y apareciera otra, falla con un mensaje claro.
"""

import struct
from pathlib import Path

import dnfile

DLL_RELATIVE = Path("SKALD Against the Black Priory_Data") / "Managed" / "SKALDAssembly.dll"

# Tamaño del operando de cada instrucción IL de un byte (las que no están: sin operando).
_OPERAND_1BYTE = {
    0x0E: 1, 0x0F: 1, 0x10: 1, 0x11: 1, 0x12: 1, 0x13: 1,  # ldarg.s … stloc.s
    0x1F: 1, 0x20: 4, 0x21: 8, 0x22: 4, 0x23: 8,            # ldc.i4.s, ldc.i4, ldc.i8, ldc.r4, ldc.r8
    0x27: 4, 0x28: 4, 0x29: 4,                              # jmp, call, calli
    0x6F: 4, 0x70: 4, 0x71: 4, 0x72: 4, 0x73: 4, 0x74: 4, 0x75: 4, 0x79: 4,
    0x7B: 4, 0x7C: 4, 0x7D: 4, 0x7E: 4, 0x7F: 4, 0x80: 4, 0x81: 4, 0x8C: 4, 0x8D: 4, 0x8F: 4,
    0xA3: 4, 0xA4: 4, 0xA5: 4, 0xC2: 4, 0xC6: 4, 0xD0: 4, 0xDD: 4, 0xDE: 1,
}
_OPERAND_1BYTE.update({op: 1 for op in range(0x2B, 0x38)})  # saltos cortos
_OPERAND_1BYTE.update({op: 4 for op in range(0x38, 0x45)})  # saltos largos
# Instrucciones con prefijo 0xFE.
_OPERAND_FE = {0x06: 4, 0x07: 4, 0x09: 2, 0x0A: 2, 0x0B: 2, 0x0C: 2, 0x0D: 2, 0x0E: 2, 0x12: 1, 0x15: 4, 0x16: 4,
               0x19: 1, 0x1C: 4}
_BRANCHES = set(range(0x2B, 0x45))


class ExtractionError(RuntimeError):
    pass


class _Assembly:
    """Acceso mínimo a la DLL: nombres de tipos, métodos, campos y cuerpos IL."""

    def __init__(self, path: Path):
        self.pe = dnfile.dnPE(str(path))
        self.md = self.pe.net.mdtables
        self.data = self.pe.__data__
        self.method_type = {}  # índice de fila MethodDef (1..N) -> nombre del tipo que lo declara
        self.types = {}
        for t in self.md.TypeDef:
            name = str(t.TypeName)
            self.types[name] = t
            for m in t.MethodList:
                self.method_type[m.row_index] = name

    def methods(self, type_name):
        t = self.types.get(type_name)
        if t is None:
            raise ExtractionError(f"No se encuentra el tipo {type_name} en la DLL")
        return {str(m.row.Name): m.row for m in t.MethodList}

    def il(self, method_row):
        offset = self.pe.get_offset_from_rva(method_row.Rva)
        header = self.data[offset]
        if header & 0x3 == 0x2:  # cabecera "tiny"
            return self.data[offset + 1: offset + 1 + (header >> 2)]
        flags_size = struct.unpack_from("<H", self.data, offset)[0]
        header_size = (flags_size >> 12) * 4
        code_size = struct.unpack_from("<I", self.data, offset + 4)[0]
        return self.data[offset + header_size: offset + header_size + code_size]

    def member(self, token):
        """(tipo, nombre, nº de parámetros) de un método o campo referenciado por un token."""
        table, row = token >> 24, token & 0xFFFFFF
        if table == 0x04:
            return None, str(self.md.Field[row - 1].Name), 0
        if table == 0x06:
            m = self.md.MethodDef[row - 1]
            return self.method_type.get(row, "?"), str(m.Name), _param_count(m.Signature)
        if table == 0x0A:
            m = self.md.MemberRef[row - 1]
            return "?", str(m.Name), _param_count(m.Signature)
        return "?", f"token_{token:08x}", 0

    def user_string(self, token):
        return self.pe.net.user_strings.get(token & 0xFFFFFF).value


def _param_count(signature):
    blob = signature.value if hasattr(signature, "value") else bytes(signature)
    b = blob[1]  # blob[0] = convención de llamada; luego el nº de parámetros comprimido
    if b < 0x80:
        return b
    if b < 0xC0:
        return ((b & 0x3F) << 8) | blob[2]
    return ((b & 0x1F) << 24) | (blob[2] << 16) | (blob[3] << 8) | blob[4]


def _decode(il):
    """Lista de (opcode, operando) del cuerpo IL."""
    out, i = [], 0
    while i < len(il):
        op = il[i]
        i += 1
        if op == 0xFE:
            op2 = il[i]
            i += 1
            size = _OPERAND_FE.get(op2, 0)
            operand = int.from_bytes(il[i:i + size], "little", signed=True) if size else None
            out.append((0xFE00 | op2, operand))
            i += size
            continue
        if op == 0x45:  # switch
            n = struct.unpack_from("<I", il, i)[0]
            i += 4 + 4 * n
            out.append((op, None))
            continue
        size = _OPERAND_1BYTE.get(op, 0)
        signed = op in (0x1F, 0x20, 0x21) or op in _BRANCHES
        operand = int.from_bytes(il[i:i + size], "little", signed=signed) if size else None
        out.append((op, operand))
        i += size
    return out


# ---------------------------------------------------------------------------------------------
# FrameOffsetControl

class _Offset:
    def __init__(self, x=0, y=0, frame=0, rotate_left=False, flipped=False):
        self.x, self.y, self.frame, self.rotate_left, self.flipped = x, y, frame, rotate_left, flipped


class _Container:
    def __init__(self, anchor, base_x, base_y):
        self.anchor, self.base_x, self.base_y = anchor, base_x, base_y
        self.offsets = {}

    def add(self, frame, data):
        # OffsetContainer.Add: suma el desplazamiento base y el del contenedor "ancla" en ese fotograma.
        data.x += self.base_x
        data.y += self.base_y
        if frame not in self.offsets:
            if self.anchor is not None and frame in self.anchor.offsets:
                anchor = self.anchor.offsets[frame]
                data.x += anchor.x
                data.y += anchor.y
            self.offsets[frame] = data


def _make_offset(args):
    n = len(args)
    if n == 0:
        return _Offset()
    if n == 1:
        return _Offset(frame=args[0])
    if n == 2:
        return _Offset(args[0], args[1])
    if n == 3:
        return _Offset(args[0], args[1], args[2])
    if n == 5:
        return _Offset(args[0], args[1], args[2], bool(args[3]), bool(args[4]))
    raise ExtractionError(f"Constructor de OffsetData con {n} parámetros no previsto")


def extract_frame_offsets(asm: _Assembly):
    methods = asm.methods("FrameOffsetControl")
    statics = {}     # campos estáticos con valor entero (índices de animación)
    containers = {}  # campo estático -> _Container
    built = {}       # método generador -> _Container devuelto

    def run(method_name):
        if method_name in built:
            return built[method_name]
        stack = []
        for op, arg in _decode(asm.il(methods[method_name])):
            if op == 0x15:
                stack.append(-1)
            elif 0x16 <= op <= 0x1E:
                stack.append(op - 0x16)
            elif op in (0x1F, 0x20):
                stack.append(arg)
            elif op == 0x14:
                stack.append(None)
            elif op == 0x7E:  # ldsfld
                _, name, _ = asm.member(arg)
                stack.append(containers.get(name, statics.get(name)))
            elif op == 0x80:  # stsfld
                _, name, _ = asm.member(arg)
                value = stack.pop()
                if isinstance(value, _Container):
                    containers[name] = value
                else:
                    statics[name] = value
            elif op in _BRANCHES:
                # Solo aparecen en "if (contenedor == null)": se sigue de largo (se construye siempre).
                if op not in (0x2B, 0x38):  # br/br.s incondicional no saca nada de la pila
                    stack.pop()
            elif op == 0x25:  # dup
                stack.append(stack[-1])
            elif op == 0x26:  # pop
                stack.pop()
            elif op == 0x8D:  # newarr
                stack.append([None] * stack.pop())
            elif op == 0xA2:  # stelem.ref
                value, index, array = stack.pop(), stack.pop(), stack.pop()
                array[index] = value
            elif op in (0x58, 0x59, 0x5A):  # add, sub, mul
                b, a = stack.pop(), stack.pop()
                stack.append(a + b if op == 0x58 else a - b if op == 0x59 else a * b)
            elif op == 0x73:  # newobj
                type_name, _, n = asm.member(arg)
                args = [stack.pop() for _ in range(n)][::-1]
                if type_name == "OffsetData":
                    stack.append(_make_offset(args))
                elif type_name == "OffsetContainer":
                    anchor = args[0] if n == 3 else None
                    stack.append(_Container(anchor, args[-2], args[-1]))
                else:
                    raise ExtractionError(f"newobj de {type_name} no previsto en {method_name}")
            elif op in (0x28, 0x6F):  # call, callvirt
                type_name, name, n = asm.member(arg)
                if name == "Add":
                    args = [stack.pop() for _ in range(n)][::-1]
                    container = stack.pop()
                    frame, data = args
                    if isinstance(data, list):
                        for i, d in enumerate(data):
                            container.add(frame + i, d)
                    else:
                        container.add(frame, data)
                elif name in methods and name.startswith("get"):
                    stack.append(run(name))
                elif name == "logError":
                    stack.pop()
                else:
                    raise ExtractionError(f"Llamada a {type_name}.{name} no prevista en {method_name}")
            elif op == 0x2A:  # ret
                result = stack.pop() if stack else None
                built[method_name] = result
                return result
            elif op == 0x00:
                pass
            else:
                raise ExtractionError(f"Instrucción IL 0x{op:X} no prevista en FrameOffsetControl.{method_name}")
        return None

    run(".cctor")  # índices (bounceIndex, swingIndex…)
    names = {
        "torso": "getTorsoOffsetContainer", "cloak": "getCloakOffsetContainer", "arms": "getArmsOffsetContainer",
        "legs": "getLegsOffsetContainer", "head": "getHeadOffsetControl", "shield": "getShieldOffsetControl",
        "light": "getLightOffsetControl", "weapon": "getWeaponOffsetControl", "swoosh": "getSwooshOffsetControl",
        "banner": "getBannerOffsetControl", "global": "getGlobalOffsetContainer",
    }
    result = {}
    for key, method in names.items():
        container = run(method)
        if not isinstance(container, _Container):
            raise ExtractionError(f"{method} no devolvió una tabla")
        result[key] = {str(f): [o.x, o.y, o.frame, int(o.rotate_left), int(o.flipped)]
                       for f, o in sorted(container.offsets.items())}
    return result


# ---------------------------------------------------------------------------------------------
# C64Color

def extract_marker_colors(asm: _Assembly):
    """Colores marcador SWAP_* (hex) asignados en el constructor estático de C64Color."""
    methods = asm.methods("C64Color")
    last_string = None
    pending = None
    colors = {}
    for op, arg in _decode(asm.il(methods[".cctor"])):
        if op == 0x72:  # ldstr
            last_string = asm.user_string(arg)
        elif op == 0x73:  # newobj ColorData(string)
            type_name, _, n = asm.member(arg)
            pending = last_string if (type_name == "ColorData" and n == 1) else None
        elif op == 0x80:  # stsfld
            _, name, _ = asm.member(arg)
            if name.startswith("SWAP_") and pending:
                colors[name] = pending.upper()
            pending = None
    if len(colors) < 10:
        raise ExtractionError("No se encontraron los colores marcador de C64Color")
    return colors


def extract_code_tables(game_dir: Path):
    path = Path(game_dir) / DLL_RELATIVE
    if not path.exists():
        raise ExtractionError(f"No se encuentra {path}")
    asm = _Assembly(path)
    return extract_frame_offsets(asm), extract_marker_colors(asm)
