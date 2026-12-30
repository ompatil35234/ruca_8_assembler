#include <cstdint>
#include <iostream>
#include <fstream>
#include <string>
#include <vector>

#include "common.hpp"


int main(int argc, char **argv) {
	if(argc == 1 || (argc == 2 && std::string(argv[1]) == "--help")) {
		std::string msg = R"(r8ec:
  r8ec SOURCE [-o OUTPUT]... [-FLAGS]...
    Assembles a RUCA-8-compliant file in accordance with the RUCA-8-E0
specification. Supports the zipped extension.
  -o        output full program to next argument as combined program
  -p        output program ROM to next argument as split program
  -m        output RAM to next argument as split program
  -rom      output program ROM to next argument as raw binary
  -ram      output RAM to next argument as raw binary
  -q        suppress warnings

`-o`, `-p` and `-m`, and `-rom` and `-ram` are not mutually exclusive, but
without `-q`, will cause a warning. If no source is given, input is read from
stdin.

  r8ec file.ruca8 -o file.r8e0
  r8ec file.ruca8 -p file.r8e0p -m file.r8e0m   # split output into two files
  r8ec file.ruca8 -rom file.rom.bin -ram file.ram.bin   # make binary files
  r8ec file.ruca8 -rom file.rom.bin -m file.r8e0m       # valid, but will warn
  r8ec file.ruca8 -rom file.rom.bin -m file.r8e0m -q    # suppress warnings
  r8ec file.ruca8 -rom file.rom.bin -m file.r8e0m -o file.r8e0 -q   # valid too!
)";
		if(argc == 2 && std::string(argv[1]) == "--help") {
			std::cout << msg << std::endl;
			return 0;
		} else {
			std::cerr << msg << std::endl;
			return 1;
		}
	}
	bool output_o = false;
	bool output_p = false;
	bool output_m = false;
	bool output_rom = false;
	bool output_ram = false;
	std::string input_path;
	std::string output_path_o;
	std::string output_path_p;
	std::string output_path_m;
	std::string output_path_rom;
	std::string output_path_ram;
	bool suppress_warnings = false;
	for(int i = 1; i < argc; i++) {
		std::string s = argv[i];
		if(s == "-q") {
			suppress_warnings = true;
			continue;
		}
		if(s == "-o") {
			if(output_o) {
				std::cerr << "Cannot output combined program to multiple files." << std::endl;
				return 1;
			}
			if(++i < argc) {
				output_o = true;
				output_path_o = argv[i];
			} else {
				std::cerr << "`-o` cannot end an argument list." << std::endl;
				return 1;
			}
			continue;
		}
		if(s == "-p") {
			if(output_p) {
				std::cerr << "Cannot output Program ROM to multiple files." << std::endl;
				return 1;
			}
			if(++i < argc) {
				output_p = true;
				output_path_p = argv[i];
			} else {
				std::cerr << "`-p` cannot end an argument list." << std::endl;
				return 1;
			}
			continue;
		}
		if(s == "-m") {
			if(output_m) {
				std::cerr << "Cannot output RAM to multiple files." << std::endl;
				return 1;
			}
			if(++i < argc) {
				output_m = true;
				output_path_m = argv[i];
			} else {
				std::cerr << "`-m` cannot end an argument list." << std::endl;
				return 1;
			}
			continue;
		}
		if(s == "-rom") {
			if(output_rom) {
				std::cerr << "Cannot output binary ROM to multiple files." << std::endl;
				return 1;
			}
			if(++i < argc) {
				output_rom = true;
				output_path_rom = argv[i];
			} else {
				std::cerr << "`-rom` cannot end an argument list." << std::endl;
				return 1;
			}
			continue;
		}
		if(s == "-ram") {
			if(output_ram) {
				std::cerr << "Cannot output binary RAM to multiple files." << std::endl;
				return 1;
			}
			if(++i < argc) {
				output_ram = true;
				output_path_ram = argv[i];
			} else {
				std::cerr << "`-ram` cannot end an argument list." << std::endl;
				return 1;
			}
			continue;
		}
		if(input_path == "") {
			input_path = s;
		} else {
			std::cerr << "Multiple input paths provided." << std::endl;
			return 1;
		}
	}
	if(!output_o && !output_p && !output_m && !output_rom && !output_ram) {
		if(!suppress_warnings) {
			std::cerr << "Warning: No output given." << std::endl;
		}
		return 0;
	}
	if(!suppress_warnings) {
		if((output_o) + (output_p || output_m) + (output_rom || output_ram) > 1) {
			std::cerr << "Warning: Outputting to multiple file types." << std::endl;
		}
	}

	std::vector<uint8_t> ROM(0x100'0000);
	std::vector<uint8_t> RAM(0x1'0000);
	uint32_t rom_size;
	uint32_t ram_size;

	std::istream *is = &std::cin;
	std::ifstream file;
	if(input_path != "") {
		file.open(input_path);
		if(!file) {
			std::cerr << "Could not open input file." << std::endl;
			return 1;
		}
		is = &file;
	} else {
		if(std::cin.eof()) {
			std::cerr << "No input file provided and stdin is empty." << std::endl;
			return 1;
		}
	}

	if(int ret = assemble_is(ROM.data(), RAM.data(), rom_size, ram_size, *is, input_path)) {
		return ret;
	}

	uint8_t rom_xor[4] = { 0, 0, 0, 0 };
	uint8_t ram_xor[4] = { 0, 0, 0, 0 };
	if(output_o || output_p) {
		for(int i = 0; i < (rom_size + 3) / 4; i++) {
			rom_xor[0] ^= ROM[i*4];
			rom_xor[1] ^= ROM[i*4 + 1];
			rom_xor[2] ^= ROM[i*4 + 2];
			rom_xor[3] ^= ROM[i*4 + 3];
		}
	}
	if(output_o || output_m) {
		for(int i = 0; i < (ram_size + 3) / 4; i++) {
			ram_xor[0] ^= RAM[i*4];
			ram_xor[1] ^= RAM[i*4 + 1];
			ram_xor[2] ^= RAM[i*4 + 2];
			ram_xor[3] ^= RAM[i*4 + 3];
		}
	}

	if(output_o) {
		std::ofstream file_o(output_path_o, std::ios::binary);
		if(!file_o) {
			std::cerr << "Could not open output file." << std::endl;
			return 1;
		}
		uint8_t buf[32] = {
			(uint8_t)'\xA1', 'R', '8', 'E', '0', (uint8_t)'\xB3', 'K', '\0',
			'O', 'M', 'P', '\0', '\x3D', '\x00', '\x01', '\x00'
		};
		buf[16] = rom_size;
		buf[17] = rom_size >> 8;
		buf[18] = rom_size >> 16;
		buf[19] = rom_size >> 24; // better be 0

		buf[20] = ram_size;
		buf[21] = ram_size >> 8;
		buf[22] = ram_size >> 16;
		buf[23] = ram_size >> 24; // again, better be 0

		buf[24] = rom_xor[0];
		buf[25] = rom_xor[1];
		buf[26] = rom_xor[2];
		buf[27] = rom_xor[3];

		buf[28] = ram_xor[0];
		buf[29] = ram_xor[1];
		buf[30] = ram_xor[2];
		buf[31] = ram_xor[3];

		file_o.write((char*)buf, 32);
		file_o.write((char*)ROM.data(), (rom_size + 3) & 0x1FFFFFC);
		file_o.write((char*)RAM.data(), (ram_size + 3) & 0x1FFFC);
	}

	if(output_p) {
		std::ofstream file_p(output_path_p, std::ios::binary);
		if(!file_p) {
			std::cerr << "Could not open output file." << std::endl;
			return 1;
		}
		uint8_t buf[24] = {
			(uint8_t)'\xA1', 'R', '8', 'E', '0', (uint8_t)'\xB3', 'P', '\0',
			'O', 'M', 'P', '\0', '\x3D', '\x00', '\x01', '\x00'
		};
		buf[16] = rom_size;
		buf[17] = rom_size >> 8;
		buf[18] = rom_size >> 16;
		buf[19] = rom_size >> 24;

		buf[20] = rom_xor[0];
		buf[21] = rom_xor[1];
		buf[22] = rom_xor[2];
		buf[23] = rom_xor[3];

		file_p.write((char*)buf, 24);
		file_p.write((char*)ROM.data(), (rom_size + 3) & 0x1FFFFFC);
	}
	if(output_m) {
		std::ofstream file_m(output_path_m, std::ios::binary);
		if(!file_m) {
			std::cerr << "Could not open output file." << std::endl;
			return 1;
		}
		uint8_t buf[24] = {
			(uint8_t)'\xA1', 'R', '8', 'E', '0', (uint8_t)'\xB3', 'M', '\0',
			'O', 'M', 'P', '\0', '\x3D', '\x00', '\x01', '\x00'
		};
		buf[16] = ram_size;
		buf[17] = ram_size >> 8;
		buf[18] = ram_size >> 16;
		buf[19] = ram_size >> 24;

		buf[20] = ram_xor[0];
		buf[21] = ram_xor[1];
		buf[22] = ram_xor[2];
		buf[23] = ram_xor[3];

		file_m.write((char*)buf, 24);
		file_m.write((char*)RAM.data(), (ram_size + 3) & 0x1FFFC);
	}

	if(output_rom) {
		std::ofstream file_rom(output_path_rom, std::ios::binary);
		if(!file_rom) {
			std::cerr << "Could not open output file." << std::endl;
			return 1;
		}
		file_rom.write((char*)ROM.data(), rom_size);
	}
	if(output_ram) {
		std::ofstream file_ram(output_path_ram, std::ios::binary);
		if(!file_ram) {
			std::cerr << "Could not open output file." << std::endl;
			return 1;
		}
		file_ram.write((char*)RAM.data(), ram_size);
	}


	return 0;
}




