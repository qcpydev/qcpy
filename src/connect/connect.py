from typing import List
import atexit
import ctypes
import weakref
from .port_entry import Block

QUBIT_MAX_SIZE = 64
BLOCK_BYTE_SIZE = 64
QUBIT_BITS_NEEDED = 64


class Connect:
    def __init__(
        self,
        bootargs: List[str],
        qcpy_connect: str,
        qcpy_core: str,
        quack_core: str,
        quack_gpu_core: str,
    ):
        self.qcpy_core_bin_name = qcpy_core
        self.quack_core_bin_name = quack_core
        self.quack_gpu_core_bin_name = quack_gpu_core

        self.qcpy_connect = ctypes.CDLL(qcpy_connect)
        self.bootargs = [
            self.qcpy_core_bin_name,
            self.quack_core_bin_name,
            self.quack_gpu_core_bin_name,
        ] + bootargs
        self.gpu_enabled = True

        self.quantum_circuit_count = 0

        """
        try:
            subprocess.check_output(["nvcc", "--version"]).decode()
        except FileNotFoundError:
            self.gpu_enabled = False
        """
        self.bootargs += "Y" if self.gpu_enabled else "N"

        self.qcpy_connect.qcpy_boot_connect.restype = ctypes.c_int
        self.qcpy_connect.qcpy_boot_connect.argtypes = [ctypes.POINTER(ctypes.c_char_p)]

        encoded_args = [s.encode("utf-8") for s in self.bootargs]
        c_array = (ctypes.c_char_p * len(encoded_args))()

        for i, param in enumerate(encoded_args):
            c_array[i] = param

        self.qcpy_connect.qcpy_boot_connect(c_array)

        add_batch = self.qcpy_connect.dock_add_batch
        add_batch.argtypes = [
            ctypes.c_size_t,  # reg
            ctypes.c_uint8,  # size (qubits in circuit)
            ctypes.c_void_p,  # gates   (uint8[n])
            ctypes.c_void_p,  # masks   (uint64[n])
            ctypes.c_void_p,  # ctrl    (uint64[n])
            ctypes.c_void_p,  # tgt     (uint64[n])
            ctypes.c_void_p,  # params  (double[3 * n])
            ctypes.c_size_t,  # n
        ]

        add_batch.restype = None
        self.__add_batch = add_batch

        self.qcpy_connect.dock_get_qc_state.argtypes = [ctypes.c_size_t]

        self.qcpy_connect.dock_get_qc_print.argtypes = [ctypes.c_size_t]
        self.qcpy_connect.dock_get_qc_state.argtypes = [ctypes.c_size_t]

        self.qcpy_connect.dock_create_qc.argtypes = [ctypes.c_uint8]
        self.qcpy_connect.dock_create_qc.restype = ctypes.c_size_t

        # circuits with pending batched gates, flushed at interpreter exit
        self.__live_circuits = weakref.WeakSet()
        atexit.register(self.flush_all)

        assert (
            ctypes.sizeof(Block) == BLOCK_BYTE_SIZE
        ), f"Expected size 64, got {ctypes.sizeof(Block)}"

        """
        self.qcpy_connect.dock_get_qc_entries.argtypes = [
            ctypes.c_int,
            ctypes.POINTER(Block),
        ]
        self.qcpy_connect.dock_get_qc_entries.restype = ctypes.c_int
        """

    def __create_qubit_bitmask__(self, to_bitmask: List[int]) -> int:
        bitmask = 0

        for val in to_bitmask:
            if val >= QUBIT_MAX_SIZE:
                return -1

            bitmask |= 1 << val

        return bitmask

    def __create_qubit_bitpack__(self, to_bitpack: List[int]) -> int:
        bitpack = 0
        size = len(to_bitpack)

        if size >= QUBIT_MAX_SIZE:
            return -1

        for i in range(size):
            if to_bitpack[i] >= QUBIT_MAX_SIZE:
                return -1

            bitpack |= to_bitpack[i] << (i * QUBIT_BITS_NEEDED)

        return bitpack

    def __create_quantum_gate_param_bitpack__(self, to_bitpack: List[float]) -> int:
        return 0

    def unpack_qubit_bitpack(self, to_decode: int, size: int) -> List[int]:
        return [
            (to_decode >> (i * QUBIT_BITS_NEEDED)) & (QUBIT_MAX_SIZE - 1)
            for i in range(size)
        ]

    def unpack_qubit_bitmask(self, to_decode: int) -> List[int]:
        res = []
        bitmask = 0
        qubit = 0
        while bitmask < (1 << QUBIT_MAX_SIZE):
            if to_decode & bitmask:
                res.append((qubit - 1))

            bitmask = 0
            bitmask |= 1 << qubit
            qubit += 1

        return res

    def track(self, circuit) -> None:
        self.__live_circuits.add(circuit)

    def flush_all(self) -> None:
        for circuit in list(self.__live_circuits):
            circuit._flush()

    def add_batch(self, reg: int, size: int, ptrs: tuple, count: int) -> None:
        gates, masks, ctrl, tgt, params = ptrs
        self.__add_batch(reg, size, gates, masks, ctrl, tgt, params, count)

    def add_quantum_circuit(self, qubits: int) -> int:
        temp_count = self.qcpy_connect.dock_create_qc(qubits)
        self.quantum_circuit_count += 1

        return temp_count

    def get_quantum_circuit_state(self, reg: int, is_print: bool = False) -> None:
        # the circuit flushes its own pending batch before calling this
        self.qcpy_connect.dock_get_qc_state(reg)

    def print_quantum_circuit_state(self, reg: int, qubits: int) -> str:
        # circuit_draw = CircuitDrawing(qubits)
        self.qcpy_connect.dock_get_qc_print(reg)
        # return circuit_draw.make([])
        return ""
