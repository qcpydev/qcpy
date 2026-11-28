from typing import List
import ctypes
from typing import List
from .port_entry import Block, Block_Type, IMPORT_MAX_SIZE
from collections import defaultdict
from functools import lru_cache

QUBIT_MAX_SIZE = 64
BLOCK_BYTE_SIZE = 64
QUBIT_BITS_NEEDED = 6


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

        self.qcpy_connect.dock_add.argtypes = [ctypes.POINTER(Block)]
        self.qcpy_connect.dock_get_qc_state.argtypes = [ctypes.c_size_t]

        self.qcpy_connect.dock_get_qc_print.argtypes = [ctypes.c_size_t]
        self.qcpy_connect.dock_get_qc_state.argtypes = [ctypes.c_size_t]

        self.qcpy_connect.dock_create_qc.argtypes = [ctypes.c_uint8]
        self.qcpy_connect.dock_create_qc.restype = ctypes.c_size_t

        self.qcpy_connect.dock_add_new.argtypes = [
            ctypes.c_size_t,
            ctypes.c_size_t,
            ctypes.c_size_t,
            ctypes.c_size_t,
            ctypes.c_size_t,
            ctypes.c_size_t,
            ctypes.c_size_t,
            ctypes.c_uint8,
            ctypes.c_uint8,
            ctypes.c_uint8,
            ctypes.c_uint8,
            ctypes.c_uint8,
        ]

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

    def __validate_control_target_qubits__(
        self, control_list: List[int], target_list: List[int]
    ) -> bool:
        control_set = set(control_list)
        target_set = set(target_list)

        for control in control_set:
            if control in target_set:
                return False

        return True

    def add_qg_entry(
        self,
        reg: int,
        qubits: List[int],
        gate: int,
        size: int,
        controlled_qubits: List[int] = [],
        target_qubits: List[int] = [],
        theta: float = 0,
        phi: float = 0,
        lmbda: float = 0,
    ) -> None:

        assert reg != 0

        if not self.__validate_control_target_qubits__(
            controlled_qubits, target_qubits
        ):
            return

        controlled_bitmask = 0
        controlled_bitpack = 0
        target_bitmask = 0
        target_bitpack = 0
        param_bitpack = 0

        qubit_bitmask = self.__create_qubit_bitmask__(qubits)

        if controlled_qubits:
            controlled_bitmask = self.__create_qubit_bitmask__(controlled_qubits)
            controlled_bitpack = self.__create_qubit_bitpack__(controlled_qubits)

        if target_qubits:
            target_bitmask = self.__create_qubit_bitmask__(target_qubits)
            target_bitpack = self.__create_qubit_bitpack__(target_qubits)

        """
        new_block = Block()

        new_block.qubit_bitmask = self.__create_qubit_bitmask__(qubits)

        if controlled_qubits:
            new_block.controlled_bitmask = self.__create_qubit_bitmask__(
                controlled_qubits
            )
            new_block.controlled_bitpack = self.__create_qubit_bitpack__(
                controlled_qubits
            )

        if target_qubits:
            new_block.target_bitmask = self.__create_qubit_bitmask__(target_qubits)
            new_block.target_bitpack = self.__create_qubit_bitpack__(target_qubits)

        # whelp...shit this is hitting performance, fuck it lets just hit this in a int maybe
        # new_block.param_bitpack = self.__create_qubit_bitpack__([int(theta), int(phi), int(lmbda)])

        new_block.param_bitpack = 0
        new_block.reg = reg
        new_block.gate = gate
        new_block.qubits = len(qubits)
        new_block.size = size
        new_block.controlled_count = len(controlled_qubits)
        new_block.target_count = len(target_qubits)
        new_block.type = 0
        new_block.inverted = False
        new_block.big_endian = False
        new_block.used = False
        """

        self.qcpy_connect.dock_add_new(
            qubit_bitmask,
            controlled_bitmask,
            target_bitmask,
            controlled_bitpack,
            target_bitpack,
            param_bitpack,
            reg,
            gate,
            len(qubits),
            size,
            len(controlled_qubits),
            len(target_qubits),
        )

    def add_quantum_circuit(self, qubits: int) -> int:
        temp_count = self.qcpy_connect.dock_create_qc(qubits)
        self.quantum_circuit_count += 1

        return temp_count

    def get_quantum_circuit_state(self, reg: int, is_print: bool = False) -> None:
        self.qcpy_connect.dock_get_qc_state(reg)

    def print_quantum_circuit_state(self, reg: int, qubits: int) -> str:
        # circuit_draw = CircuitDrawing(qubits)
        self.qcpy_connect.dock_get_qc_print(reg)
        # return circuit_draw.make([])
        return ""
