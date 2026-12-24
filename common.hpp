#pragma once

#include <cstdint>
#include <ostream>
#include <unordered_map>


struct operand {
	enum addr_type { RR, II, SP };
	enum type_t { none_t, reg_t, prom_t, imm_t, addr_t };
	type_t type;
	union {
		uint8_t reg;
		uint32_t prom_label_id;
		uint32_t prom_label;
		uint8_t imm;
		struct {
			addr_type type;
			union {
				struct {
					uint8_t reg_hi;
					uint8_t reg_lo;
				};
				uint16_t imm_off;
			};
			int16_t off;
		} addr;
	};
};

enum class op_family : uint8_t {
	ALU_ADD = 0,
	ALU_LOG = 1,
	ALU_BIT = 2,
	BRANCH = 3,
	MOV_IMM = 4,
	FUNCTION = 5,
	SP = 6,
	HLT = 7,
	MEM = 8,
};

struct operation {
	std::string op_name;
	op_family family;
	uint8_t opc;
	operand op0;
	operand op1;
	operand op2;
	uint8_t size;
	bool valid = true;
};

enum class operand_arity { unary, any, binary };
inline std::unordered_map<uint8_t, std::pair<operand_arity, uint8_t>> alu_add_op_info = {
	{ 0b0000, {operand_arity::binary, 0b0000 }},
    { 0b0001, {operand_arity::unary,  -1 }},
    { 0b0010, {operand_arity::binary, 0b0010 }},
    { 0b0100, {operand_arity::unary,  -1 }},
    { 0b0101, {operand_arity::binary, 0b1001 }},
    { 0b0110, {operand_arity::binary, 0b1010 }},
    { 0b1001, {operand_arity::any,    0b0101 }},
    { 0b1010, {operand_arity::binary, 0b0110 }},
};

inline std::unordered_map<uint8_t, std::pair<operand_arity, uint8_t>> alu_log_op_info = {
    { 0b0000, {operand_arity::binary, 0b0000 }},
    { 0b0001, {operand_arity::binary, 0b0001 }},
    { 0b0010, {operand_arity::binary, 0b0010 }},
    { 0b0011, {operand_arity::binary, 0b0011 }},
    { 0b0100, {operand_arity::any,    0b1000 }},
    { 0b0101, {operand_arity::any,    0b1001 }},
    { 0b1000, {operand_arity::binary, 0b0100 }},
    { 0b1001, {operand_arity::binary, 0b0101 }},
    { 0b1100, {operand_arity::binary, 0b1100 }},
    { 0b1101, {operand_arity::binary, 0b1101 }},
};

inline std::unordered_map<std::string, std::pair<op_family, uint8_t>> op_name_to_family_opc = {
	{ "add", {op_family::ALU_ADD, 0b0000} },
	{ "adc", {op_family::ALU_ADD, 0b0010} },
	{ "sub", {op_family::ALU_ADD, 0b0101} },
	{ "sbb", {op_family::ALU_ADD, 0b0110} },
	{ "rsub", {op_family::ALU_ADD, 0b1001} },
	{ "rsbb", {op_family::ALU_ADD, 0b1010} },
	{ "neg", {op_family::ALU_ADD, 0b1001} },
	{ "inc", {op_family::ALU_ADD, 0b0001} },
	{ "dec", {op_family::ALU_ADD, 0b0100} },

	{ "and", {op_family::ALU_LOG, 0b0000} },
	{ "nand", {op_family::ALU_LOG, 0b0001} },
	{ "or", {op_family::ALU_LOG, 0b1101} },
	{ "nor", {op_family::ALU_LOG, 0b1100} },
	{ "imp", {op_family::ALU_LOG, 0b0101} },
	{ "nimp", {op_family::ALU_LOG, 0b0100} },
	{ "rimp", {op_family::ALU_LOG, 0b1001} },
	{ "rnimp", {op_family::ALU_LOG, 0b1000} },
	{ "xor", {op_family::ALU_LOG, 0b0010} },
	{ "xnor", {op_family::ALU_LOG, 0b0011} },
	{ "not", {op_family::ALU_LOG, 0b0101} },
	{ "mov", {op_family::ALU_LOG, 0b0100} },

	{ "shl", {op_family::ALU_BIT, 0b0000} },
	{ "sal", {op_family::ALU_BIT, 0b0000} },
	{ "shr", {op_family::ALU_BIT, 0b0100} },
	{ "sar", {op_family::ALU_BIT, 0b0110} },
	{ "rol", {op_family::ALU_BIT, 0b0001} },
	{ "ror", {op_family::ALU_BIT, 0b0101} },

	{ "jmp", {op_family::BRANCH, 0b0000} },
	{ "jnvr", {op_family::BRANCH, 0b0001} },
	{ "jz", {op_family::BRANCH, 0b0010} },
	{ "je", {op_family::BRANCH, 0b0010} },
	{ "jnz", {op_family::BRANCH, 0b0011} },
	{ "jne", {op_family::BRANCH, 0b0011} },
	{ "jo", {op_family::BRANCH, 0b0100} },
	{ "jno", {op_family::BRANCH, 0b0101} },
	{ "js", {op_family::BRANCH, 0b0110} },
	{ "jns", {op_family::BRANCH, 0b0111} },
	{ "jb", {op_family::BRANCH, 0b1000} },
	{ "jnae", {op_family::BRANCH, 0b1000} },
	{ "jc", {op_family::BRANCH, 0b1000} },
	{ "jae", {op_family::BRANCH, 0b1001} },
	{ "jnb", {op_family::BRANCH, 0b1001} },
	{ "jnc", {op_family::BRANCH, 0b1001} },
	{ "jbe", {op_family::BRANCH, 0b1010} },
	{ "jna", {op_family::BRANCH, 0b1010} },
	{ "ja", {op_family::BRANCH, 0b1011} },
	{ "jnbe", {op_family::BRANCH, 0b1011} },
	{ "jl", {op_family::BRANCH, 0b1100} },
	{ "jnge", {op_family::BRANCH, 0b1100} },
	{ "jge", {op_family::BRANCH, 0b1101} },
	{ "jnl", {op_family::BRANCH, 0b1101} },
	{ "jle", {op_family::BRANCH, 0b1110} },
	{ "jng", {op_family::BRANCH, 0b1110} },
	{ "jg", {op_family::BRANCH, 0b1111} },
	{ "jnle", {op_family::BRANCH, 0b1111} },

	// conflicts with ALU_LOG::MOV, dealt with later
	// { "mov", {op_family::MOV_IMM, 0b0000} },
	{ "call", {op_family::FUNCTION, 0b000} },
	{ "ret", {op_family::FUNCTION, 0b001} },

	{ "push", {op_family::SP, 0b100} },
	{ "pop", {op_family::SP, 0b101} },

	{ "hlt", {op_family::HLT, 0b111} },

	{ "lod", {op_family::MEM, 0b0} },
	{ "str", {op_family::MEM, 0b1} },
};


int assemble_is(uint8_t *ROM, uint8_t *RAM, uint32_t &rom_size,
		uint32_t &ram_size, std::istream &is, std::string filename);


enum class ErrorCode : int {
	Success = 0,
	GenericError, // 1
	InternalError, // 2
	EmptyIncludeStack, // 3
	NoActiveSection, // 4
	InvalidImmediate, // 5
	UnknownDirective, // 6
	RamOverflow, // 7
	RomOverflow, // 8
	TrailingCharacters, // 9
	IntegerOverflow, // 10

	LabelRedefinition, // 11
	UndefinedLabel, // 12

	InvalidToken, // 13
	InvalidEndOfLine, // 14
	InvalidEndOfToken, // 15
	InvalidCharacter, // 16
	InvalidOperation, // 17
	InvalidSectionDefinition, // 18
	InvalidLabelPrefix, // 19
	InvalidAlign, // 20
	InvalidFill, // 21
	InvalidOperand, // 22
	InvalidAddress, // 23
	TooManyOperands, // 24
	AddressOffsetOutOfRange, // 25
};

inline void print_ec(ErrorCode ec, std::string file_name, int lineno,
		std::ostream &o) {
	o << "Error in file \"" << file_name << "\" on line " << lineno
		<< ":\t" << (int)ec << "\n";
}


