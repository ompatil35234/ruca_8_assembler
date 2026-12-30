#include <charconv>
#include <cstring>
#include <iostream>
#include <pthread.h>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>
#include <string>
#include <cstdint>
#include <istream>

#include "common.hpp"


std::vector<std::string_view> tokenize(const std::string &s, ErrorCode &ec) {
	// splits on ' ', '\t', and around ',', '(', ')', and ':'
	// dies on '\n', '\r', '\v', '\f'
	std::vector<std::string_view> ret;
	bool in_str = false;
	bool escaped = false;
	int curr_l = 0;
	bool whitespace_run = true;
	char str_start;
	for(int i = 0; i <= s.size(); i++) {
		int c = s[i];
		if(c == '\n' || c == '\r' || c == '\v' || c == '\f') {
			std::cerr << "Invalid token ("
				<< ((c == '\n' || c == '\r') ? (c == '\n' ? "\\n" : "\\r")
						: (c == '\v' ? "\\v" : "\\f"))
				<< ") in tokenizer parameter list."
				<< std::endl;
			ec = ErrorCode::InvalidToken;
			return ret;
		}
		if(in_str) {
			if(!escaped) {
				if(c == str_start) {
					in_str = false;
					ret.push_back(std::string_view(
								s.data() + curr_l, i - curr_l + 1));
					curr_l = i + 1;
					whitespace_run = true;
				} else if(c == '\\') {
					escaped = true;
				}
			} else {
				// technically `\xAB` is lexed "wrong", and can be trivially
				// fixed by adding a `escaped_rem_length` flag, or just skipping
				// over the next two characters, but this works well enough that
				// the next stage can deal with the problem, and that's what
				// coding is all about: procrastinating problems until you no
				// longer can

				escaped = false;
			}
			continue;
		}
		if(c == '"' || c == '\'') {
			if(whitespace_run) {
				curr_l = i;
				whitespace_run = false;
			}
			in_str = true;
			str_start = c;
			escaped = false;
			continue;
		}
		if(c == ' ' || c == '\t' || (i == s.size() && c == '\0')) {
			if(!whitespace_run) {
				ret.push_back(std::string_view(
							s.data() + curr_l, i - curr_l));
				whitespace_run = true;
			}
			curr_l = i + 1;
			continue;
		}
		if(c == ',' || c == '(' || c == ')' || c == ':') {
			if(!whitespace_run) {
				ret.push_back(std::string_view(
							s.data() + curr_l, i - curr_l));
			}
			whitespace_run = true;
			ret.push_back(std::string_view(
						s.data() + i, 1));
			curr_l = i + 1;
			continue;
		}
		if(c <= 31 || c == 127) {
			std::cerr << "Non-printable character in file." << std::endl;
			ec = ErrorCode::InvalidToken;
			return {};
		}
		whitespace_run = false;
	}
	ec = ErrorCode::Success;
	return ret;
}

uint8_t parse_single_int(char c, ErrorCode &ec) {
	ec = ErrorCode::Success;
	if (c >= '0' && c <= '9') {
		return c - '0';
	} else if (c >= 'A' && c <= 'F') {
		return c - 'A' + 10;
	} else if (c >= 'a' && c <= 'f') {
		return c - 'a' + 10;
	} else {
		ec = ErrorCode::InvalidToken;
		return 0;
	}
}

std::string to_lower(const std::string_view str, bool &isalpha) {
	std::string ret;
	isalpha = true;
	for (char c : str) {
		if (c >= 'a' && c <= 'z') {
			ret.push_back(c);
		} else if (c >= 'A' && c <= 'Z') {
			ret.push_back(c + 'a' - 'A');
		} else {
			ret.push_back(c);
			isalpha = false;
		}
	}
	return ret;
}

uint16_t parse_int(const std::vector<std::string_view> &tokens, int &index,
		ErrorCode &ec, bool bit8 = true, bool accepts_sign = true) {
	// `uint16_t`, `uint8_t`, `int12_t`, it's all just a truncated `uint16_t`
	if (index >= tokens.size()) {
		ec = ErrorCode::InvalidEndOfLine;
		return 0;
	}
	const std::string_view &tok = tokens[index++];
	int i = 0;
	if (tok.size() < 2 || tok[i++] != '$') {
		ec = ErrorCode::InvalidToken;
		return 0;
	}
	uint32_t sign = 1;
	if (tok[1] == '-') {
		sign = -1;
		i++;
		if (!accepts_sign) {
			ec = ErrorCode::InvalidToken;
			return 0;
		}
	}
	uint32_t value = 0;
	uint32_t base = 10;
	if (tok.size() >= i + 2 && tok[i] == '0' &&
			(tok[i+1] < '0' || tok[i+1] > '9')) {
		i++;
		if (tok[i] == 'b') {
			base = 2;
		} else if (tok[i] == 'o') {
			base = 8;
		} else if (tok[i] == 'x') {
			base = 16;
		} else {
			ec = ErrorCode::InvalidToken;
			return 0;
		}
		i++;
	}
	if (i == tok.size()) {
		ec = ErrorCode::InvalidToken;
		return 0;
	}
	for (; i < tok.size(); i++) {
		uint8_t c = tok[i];
		c = parse_single_int(c, ec);
		if (ec != ErrorCode::Success) {
			return 0;
		}
		if (c >= base) {
			ec = ErrorCode::InvalidToken;
			return 0;
		}
		value *= base;
		value += c;
		if (value > 0xFFFF
				|| (sign == -1 && value > 0x8000)
				|| (bit8 && value > 0xFF)
				|| (bit8 && sign == -1 && value > 0x80)) {
			ec = ErrorCode::IntegerOverflow;
			return 0;
		}
	}
	ec = ErrorCode::Success;
	return value * sign;
}

uint8_t parse_register(const std::string_view &token, int &index,
		ErrorCode &ec) {
	ec = ErrorCode::Success;
	if (token[index] == '%') {
		index++;
		if (token.size() < 3) {
			ec = ErrorCode::InvalidEndOfToken;
			return 0;
		}
		if (token.size() > 4) {
			ec = ErrorCode::TrailingCharacters;
			return 0;
		}
		if (token[index] != 'r' && token[index] != 'R') {
			ec = ErrorCode::InvalidToken;
			return 0;
		}
		index++;
		uint8_t c = token[index++];
		if ('0' > c || '9' < c) {
			ec = ErrorCode::InvalidToken;
			return 0;
		}
		c -= '0';
		if (token.size() > 3) {
			uint8_t c2 = token[index++];
			if ('0' > c2 || '9' < c2) {
				ec = ErrorCode::InvalidToken;
				return 0;
			}
			c2 -= '0';
			c = c * 10 + c2;
		}
		if (c > 15) {
			ec = ErrorCode::InvalidToken;
			return 0;
		}
		return c;
	} else {
		ec = ErrorCode::InvalidToken;
		return 0;
	}
}

uint8_t parse_single_char(const std::string_view &token, int &index,
		char delimiter, ErrorCode &ec) {
	if (index >= token.size()) {
		ec = ErrorCode::InvalidEndOfLine;
		return 0;
	}
	ec = ErrorCode::Success;
	if (token[index] == '\\') {
		index++;
		if (index == token.size()) {
			ec = ErrorCode::InvalidEndOfToken;
			return 0;
		}
		// '\0', '\t', '\n', '\"', '\'', '\\', and '\xXY'
		switch (token[index++]) {
			case '0': return 0;
			case 't': return '\t';
			case 'n': return '\n';
			case '"': return '\"';
			case '\'': return '\'';
			case '\\': return '\\';
			case 'x': {
						  if (index + 2 > token.size()) {
							  ec = ErrorCode::InvalidEndOfToken;
							  return 0;
						  }
						  uint8_t c = parse_single_int(token[index++], ec) << 4;
						  if (ec != ErrorCode::Success) { return 0; }
						  c |= parse_single_int(token[index++], ec);
						  if (ec != ErrorCode::Success) { return 0; }
						  return c;
					  }
			default:
				ec = ErrorCode::InvalidCharacter;
				return 0;
		}
	}
	if (token[index] <= 31 || token[index] == 127) {
		ec = ErrorCode::InvalidCharacter;
		return 0;
	}
	if (token[index] == delimiter) {
		ec = ErrorCode::TrailingCharacters;
		return 0;
	}
	return token[index++];
}

std::vector<uint8_t> parse_immediate(const std::vector<std::string_view> &tokens,
		int &index, ErrorCode &ec) {
	if (index >= tokens.size()) {
		ec = ErrorCode::InvalidEndOfLine;
		return {};
	}
	const std::string_view tok = tokens[index++];
	int i = 0;

	
	if (tok.size() < 2 || tok[i++] != '$') {
		ec = ErrorCode::InvalidToken;
		return {};
	}

	if (tok[i] != '\'' && tok[i] != '"') {
		uint16_t value = parse_int(tokens, index = index - 1, ec);
		if (ec != ErrorCode::Success) {
			return {};
		}
		return { static_cast<uint8_t>(value) };
	}

	if (tok[i] == '\'') {
		i++;
		uint8_t c = parse_single_char(tok, i, '\'', ec);
		if (ec != ErrorCode::Success) {
			return {};
		}
		if (i >= tok.size()) {
			ec = ErrorCode::InvalidEndOfToken;
			return {};
		}
		if (tok[i++] != '\'') {
			ec = ErrorCode::InvalidToken;
			return {};
		}
		if (i != tok.size()) {
			ec = ErrorCode::TrailingCharacters;
			return {};
		}
		return { c };
	}

	if (tok[i] == '"') {
		i++;
		std::vector<uint8_t> ret;
		if (i == tok.size()) {
			ec = ErrorCode::InvalidEndOfToken;
			return {};
		}
		for (; i < tok.size() - 1;) {
			uint8_t c = parse_single_char(tok, i, '"', ec);
			if (ec != ErrorCode::Success) {
				return {};
			}
			ret.push_back(c);
		}
		if (tok[i++] != '"') {
			ec = ErrorCode::InvalidToken;
			return {};
		}
		ec = ErrorCode::Success;
		return ret;
	}

	ec = ErrorCode::InvalidToken;
	return {};
}

operand parse_operand(const std::vector<std::string_view> &tokens, int &index,
		std::unordered_map<std::string, uint32_t> &prom_labels,
		std::unordered_map<std::string, uint16_t> &ram_labels,
		ErrorCode &ec) {
	// doesn't consume comma
	// %R1, %r2 -> reg_t (reg)
	// .lab -> prom_t (uid in prom)
	// _loc:hi -> imm_t (uid in ram)
	// $1, $'a', $"A" -> imm_t (imm)
	// $3(%r1,%r2) -> addr_t, RR (reg_hi, reg_lo, off)
	// $3($0xFF00) -> addr_t, II (imm_off, off)
	ec = ErrorCode::Success;
	if (index >= tokens.size()) {
		ec = ErrorCode::InvalidEndOfLine;
		return { operand::none_t };
	}
	std::string_view tok = tokens[index];
	int i = 0;
	if (tok[i] == '%') {
		index++;
		operand ret;
		ret.type = operand::reg_t;
		ret.reg = parse_register(tok, i, ec);
		if (ec != ErrorCode::Success) {
			return { operand::none_t };
		}
		return ret;
	}

	if (tok[i] == '.') {
		// yes, accept `.`, `.123`, etc
		i++;
		index++;
		for (; i < tok.size(); i++) {
			char c = tok[i];
			if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
						|| (c >= '0' && c <= '9') || c == '_')) {
				ec = ErrorCode::InvalidCharacter;
				return { operand::none_t };
			}
		}
		std::string tok_str = std::string(tok);
		operand ret;
		ret.type = operand::prom_t;
		auto it = prom_labels.find(tok_str);
		if (it == prom_labels.end()) {
			ret.prom_label_id = prom_labels.size();
			prom_labels.insert({ tok_str, prom_labels.size() });
		} else {
			ret.prom_label_id = it->second;
		}
		return ret;
	}

	if (tok[i] == '_') {
		i++;
		index++;
		for (; i < tok.size(); i++) {
			char c = tok[i];
			if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
						|| (c >= '0' && c <= '9') || c == '_')) {
				ec = ErrorCode::InvalidCharacter;
				return { operand::none_t };
			}
		}
		std::string tok_str = std::string(tok);
		operand ret;
		auto it = ram_labels.find(tok_str);
		if (it == ram_labels.end()) {
			ec = ErrorCode::UndefinedLabel;
			return { operand::none_t };
		}
		if (tokens.size() > index && tokens[index] == ":") {
			index++;
			ret.type = operand::imm_t;
			if (tokens.size() > index) {
				if (tokens[index] == "hi") {
					index++;
					ret.imm = it->second >> 8;
					return ret;
				} else if (tokens[index] == "lo") {
					index++;
					ret.imm = it->second & 0xFF;
					return ret;
				} else {
					ec = ErrorCode::InvalidToken;
					return { operand::none_t };
				}
			} else {
				ec = ErrorCode::InvalidEndOfLine;
				return { operand::none_t };
			}
		} else {
			ec = ErrorCode::InvalidEndOfLine;
			return { operand::none_t };
		}
	}
	
	if (tok[i] == '$') {
		if (index + 1 == tokens.size() || tokens[index + 1] == ",") {
			std::vector<uint8_t> imm  = parse_immediate(tokens, index, ec);
			if (ec == ErrorCode::Success && imm.size() == 1) {
				operand ret;
				ret.type = operand::imm_t;
				ret.imm = imm[0];
				return ret;
			} else {
				if(ec == ErrorCode::Success) {
					ec = ErrorCode::InvalidToken;
				}
				return { operand::none_t };
			}
		}
	}

	// address...
	uint16_t offset = 0;
	if (tok[i] == '$') {
		offset = parse_int(tokens, index, ec, false);
		if (ec != ErrorCode::Success) {
			return { operand::none_t };
		}
	}
	if (index + 2 > tokens.size()) {
		ec = ErrorCode::InvalidEndOfToken;
		return { operand::none_t };
	}
	if (tokens[index++] != "(") {
		ec = ErrorCode::InvalidToken;
		return { operand::none_t };
	}
	tok = tokens[index];
	if (tok[0] == '%') {
		index++;
		if (tok == "%sp" || tok == "%SP" || tok == "%sP" || tok == "%Sp") {
			if (index >= tokens.size()) {
				ec = ErrorCode::InvalidEndOfLine;
				return { operand::none_t };
			}
			if (tokens[index++] != ")") {
				ec = ErrorCode::InvalidToken;
				return { operand::none_t };
			}
			operand ret;
			ret.type = operand::addr_t;
			ret.addr.type = operand::SP;
			ret.addr.off = offset;
			return ret;
		}
		if (index + 2 >= tokens.size()) {
			ec = ErrorCode::InvalidEndOfLine;
			return { operand::none_t };
		}
		uint8_t reg_hi = parse_register(tok, i, ec);
		if (ec != ErrorCode::Success) {
			return { operand::none_t };
		}
		if (tokens[index++] != ":") {
			ec = ErrorCode::InvalidToken;
			return { operand::none_t };
		}
		i = 0;
		tok = tokens[index++];
		uint8_t reg_lo = parse_register(tok, i, ec);
		if (ec != ErrorCode::Success) {
			return { operand::none_t };
		}
		i = 0;
		if (tokens[index++] != ")") {
			ec = ErrorCode::InvalidToken;
			return { operand::none_t };
		}
		operand ret;
		ret.type = operand::addr_t;
		ret.addr.type = operand::RR;
		ret.addr.reg_hi = reg_hi;
		ret.addr.reg_lo = reg_lo;
		ret.addr.off = offset;
		return ret;
	}
	uint16_t abs_addr; // without offset
	if (tok[0] == '$') {
		abs_addr = parse_int(tokens, index, ec, false);
		if (ec != ErrorCode::Success) {
			return { operand::none_t };
		}
	} else if (tok[0] == '_') {
		index++;
		for (i = 1; i < tok.size(); i++) {
			char c = tok[i];
			if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
						|| (c >= '0' && c <= '9') || c == '_')) {
				ec = ErrorCode::InvalidCharacter;
				return { operand::none_t };
			}
		}
		std::string tok_str = std::string(tok);
		auto it = ram_labels.find(tok_str);
		if (it == ram_labels.end()) {
			ec = ErrorCode::UndefinedLabel;
			return { operand::none_t };
		} else {
			abs_addr = it->second;
		}
	} else {
		ec = ErrorCode::InvalidToken;
		return { operand::none_t };
	}
	if (index >= tokens.size()) {
		ec = ErrorCode::InvalidEndOfLine;
		return { operand::none_t };
	}
	if (tokens[index++] != ")") {
		ec = ErrorCode::InvalidToken;
		return { operand::none_t };
	}
	operand ret;
	ret.type = operand::addr_t;
	ret.addr.type = operand::II;
	ret.addr.imm_off = abs_addr;
	ret.addr.off = offset;
	return ret;
}

void update_prom_label(operand &op,
		const std::unordered_map<std::string, uint32_t> &prom_labels,
		const std::vector<std::string> &prom_labels_used_rev,
		ErrorCode &ec) {
	ec = ErrorCode::Success;
	if (op.type != operand::prom_t) { return; }
	auto it = prom_labels.find(prom_labels_used_rev[op.prom_label_id]);
	if (it == prom_labels.end()) {
		ec = ErrorCode::UndefinedLabel;
		return;
	}
	op.prom_label = it->second;
}


enum section { section_data, section_text };

std::vector<operation> parse_istream(std::istream &is, uint8_t *const RAM,
		uint32_t &ram_size,
		std::vector<std::string> &file_line,
		std::vector<std::string_view> &file_filename,
		std::vector<int> &file_lineno,
		std::vector<std::vector<std::string_view>> &file_tokens,
		std::vector<section> &file_section,
		std::unordered_map<std::string, uint32_t> &prom_labels,
		const std::string &filename, std::vector<int> &location_of_operation,
		ErrorCode &ec) {
	prom_labels.clear();
	ram_size = 0;
	ec = ErrorCode::Success;

	std::vector<operation> operations;
	std::unordered_map<std::string, uint16_t> ram_labels_rev;
	int num_errors = 0;

	std::string line;
	while (std::getline(is, line)) {
		file_line.push_back(std::move(line));
	}

	for (int index = 0; index < file_line.size(); index++) {
		file_tokens.push_back(tokenize(file_line[index], ec));
		file_filename.push_back(index == 0 ? filename : file_filename[index-1]);
		file_lineno.push_back(index == 0 ? 1 : file_lineno[index-1] + 1);
		file_section.push_back(index == 0 ? section_text : file_section[index-1]);
		if (ec != ErrorCode::Success) {
			print_ec(ec, std::string(file_filename[index]), file_lineno[index],
					std::cout);
			num_errors++;
			continue;
		}
		for (int i = 0; i < file_tokens[index].size(); i++) {
			if (file_tokens[index][i].size() >= 2 &&
					file_tokens[index][i][0] == '/' &&
					file_tokens[index][i][1] == '/') {
				file_tokens[index].resize(i);
			}
		}
		if (file_tokens[index].size() == 0) { continue; }
		if (file_tokens[index][0] == "#") { // cpp directive
			if (file_tokens[index].size() < 3) {
				ec = ErrorCode::InvalidEndOfLine;
				print_ec(ec, std::string(file_filename[index]), file_lineno[index],
						std::cout);
				num_errors++;
				continue;
			}
			auto [ptr, from_chars_ec] =
				std::from_chars(file_tokens[index][1].data(),
					file_tokens[index][1].data() + file_tokens[index][1].size(),
					file_lineno[index]);
			file_lineno[index]--;
			if (ptr != file_tokens[index][1].data() + file_tokens[index][1].size()
					|| from_chars_ec != std::errc{}) {
				ec = ErrorCode::InvalidToken;
				print_ec(ec, std::string(file_filename[index]),
						file_lineno[index], std::cout);
				num_errors++;
				continue;
			}
			file_filename[index] = file_tokens[index][2];
			file_tokens[index].resize(0);
			continue;
		}
		if (file_tokens[index].size() == 1 && file_tokens[index][0][0] == '@') {
			bool isalpha;
			if (to_lower(file_tokens[index][0], isalpha) == "@data") {
				file_section[index] = section_data;
			} else if (to_lower(file_tokens[index][0], isalpha) == "@text") {
				file_section[index] = section_text;
			} else {
				ec = ErrorCode::InvalidToken;
				print_ec(ec, std::string(file_filename[index]),
						file_lineno[index], std::cout);
				num_errors++;
				continue;
			}
			file_tokens[index].resize(0);
			continue;
		}
	}

	for (int index = 0; index < file_line.size(); index++) {
		std::string file = std::string(file_filename[index]);
		int lineno = file_lineno[index];
		std::vector<std::string_view> &tokens = file_tokens[index];
		section curr_section = file_section[index];

		if (tokens.size() == 0) { continue; }

		if (curr_section != section_data) { continue; }
		if (tokens[0][0] == '_') {
			if (tokens.size() < 2) {
				ec = ErrorCode::InvalidEndOfLine;
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			if (tokens.size() > 2) {
				ec = ErrorCode::TrailingCharacters;
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			if (tokens[1] != ":") {
				ec = ErrorCode::InvalidToken;
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			ec = ErrorCode::Success;
			for (int i = 1; i < tokens[0].size(); i++) {
				char c = tokens[0][i];
				if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
							|| (c >= '0' && c <= '9') || c == '_')) {
					ec = ErrorCode::InvalidCharacter;
					print_ec(ec, file, lineno, std::cout);
					num_errors++;
					break;
				}
			}
			if (ec != ErrorCode::Success) { continue; }
			auto [it, inserted] = ram_labels_rev.insert(
					{ std::string(tokens[0]), ram_size });
			if (!inserted) {
				ec = ErrorCode::LabelRedefinition;
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			continue;
		}
		// Support DW, ALIGN, ZERO, FILL
		bool isalpha;
		std::string directive = to_lower(tokens[0], isalpha);
		if (!isalpha) {
			ec = ErrorCode::InvalidToken;
			print_ec(ec, file, lineno, std::cout);
			num_errors++;
			continue;
		}
		if (directive == "dw") {
			for (int i = 1; i < tokens.size();) {
				std::vector<uint8_t> imm = parse_immediate(tokens, i, ec);
				if (ec != ErrorCode::Success) {
					print_ec(ec, file, lineno, std::cout);
					num_errors++;
					break;
				}
				if (imm.size() + ram_size > 0xFF00) {
					for (uint8_t x : imm) {
						if (ram_size >= 0xFF00) { break; }
						RAM[ram_size++] = x;
					}
					ec = ErrorCode::RamOverflow;
					print_ec(ec, file, lineno, std::cout);
					num_errors++;
					break;
				}
				for (uint8_t x : imm) {
					RAM[ram_size++] = x;
				}
				if (tokens.size() > i) {
					if (tokens[i] != ",") {
						ec = ErrorCode::InvalidToken;
						print_ec(ec, file, lineno, std::cout);
						num_errors++;
						break;
					}
					if (tokens.size() == i + 1) {
						ec = ErrorCode::InvalidEndOfLine;
						print_ec(ec, file, lineno, std::cout);
						num_errors++;
						break;
					}
				}
				i++;
			}
			continue;
		}
		if (directive == "zero") {
			if (tokens.size() < 2) {
				ec = ErrorCode::InvalidEndOfLine;
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			if (tokens.size() > 2) {
				ec = ErrorCode::TrailingCharacters;
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			int i = 1;
			uint16_t num = parse_int(tokens, i, ec, false, false);
			if (ec != ErrorCode::Success) {
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			if (num + ram_size > 0xFF00) {
				while (ram_size < 0xFF00) {
					RAM[ram_size++] = 0x00;
				}
				ec = ErrorCode::RamOverflow;
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			for (uint16_t x = 0; x < num; x++) {
				RAM[ram_size++] = 0x00;
			}
			continue;
		}
		if (directive == "align") {
			if (tokens.size() < 2) {
				ec = ErrorCode::InvalidEndOfLine;
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			if (tokens.size() == 3) {
				ec = tokens[2] == "," ? ErrorCode::InvalidEndOfLine :
					ErrorCode::InvalidToken;
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			if (tokens.size() > 4) {
				ec = ErrorCode::TrailingCharacters;
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			if (tokens.size() == 4 && tokens[2] != ",") {
				ec = ErrorCode::InvalidToken;
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			int i = 1;
			uint16_t modulus = parse_int(tokens, i, ec, false, false);
			if (ec != ErrorCode::Success) {
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			if (modulus == 0) {
				ec = ErrorCode::InvalidAlign;
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			i++;
			uint16_t alignment = tokens.size() == 4 ?
				parse_int(tokens, i, ec, false) : 0;
			if (ec != ErrorCode::Success) {
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			alignment = (((int16_t)alignment % modulus) + modulus) % modulus;
			uint16_t offset = // (align - size) % mod
				(alignment - (ram_size % modulus) + modulus) % modulus;
			if (offset + ram_size > 0xFF00) {
				while (ram_size < 0xFF00) {
					RAM[ram_size++] = 0x00;
				}
				ec = ErrorCode::RamOverflow;
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			for (uint16_t x = 0; x < offset; x++) {
				RAM[ram_size++] = 0x00;
			}
			continue;
		}
		if (directive == "fill") {
			if (tokens.size() < 4) {
				ec = ErrorCode::InvalidEndOfLine;
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			if (tokens.size() > 4) {
				ec = ErrorCode::TrailingCharacters;
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			if (tokens[2] != ",") {
				ec = ErrorCode::InvalidToken;
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			int i = 1;
			uint16_t num = parse_int(tokens, i, ec, false, false);
			if (ec != ErrorCode::Success) {
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			i++;
			std::vector<uint8_t> val = parse_immediate(tokens, i, ec);
			if (ec != ErrorCode::Success) {
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			if ((uint32_t)num * val.size() + ram_size > 0xFF00) {
				while (ram_size < 0xFF00) {
					RAM[ram_size++] = 0x00;
				}
				ec = ErrorCode::RamOverflow;
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			for (uint16_t x = 0; x < num; x++) {
				for (uint8_t v : val) {
					RAM[ram_size++] = v;
				}
			}
			continue;
		}
		ec = ErrorCode::UnknownDirective;
		print_ec(ec, file, lineno, std::cout);
		num_errors++;
		continue;
	}

	std::unordered_map<std::string, uint32_t> prom_labels_used;

	for (int index = 0; index < file_line.size(); index++) {
		std::string file = std::string(file_filename[index]);
		int lineno = file_lineno[index];
		std::vector<std::string_view> &tokens = file_tokens[index];
		section curr_section = file_section[index];

		if (tokens.size() == 0) { continue; }

		if (curr_section != section_text) { continue; }
		if (tokens[0][0] == '.') {
			if (tokens.size() < 2) {
				ec = ErrorCode::InvalidEndOfLine;
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			if (tokens.size() > 2) {
				ec = ErrorCode::TrailingCharacters;
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			if (tokens[1] != ":") {
				ec = ErrorCode::InvalidToken;
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			ec = ErrorCode::Success;
			for (int i = 1; i < tokens[0].size(); i++) {
				char c = tokens[0][i];
				if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
							|| (c >= '0' && c <= '9') || c == '_')) {
					ec = ErrorCode::InvalidCharacter;
					print_ec(ec, file, lineno, std::cout);
					num_errors++;
					break;
				}
			}
			if (ec != ErrorCode::Success) { continue; }
			auto [it, inserted] = prom_labels.insert(
					{ std::string(tokens[0]), operations.size() });
			if (!inserted) {
				ec = ErrorCode::LabelRedefinition;
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			continue;
		}
		bool isalpha;
		std::string op_name = to_lower(tokens[0], isalpha);
		if (!isalpha) {
			ec = ErrorCode::InvalidToken;
			print_ec(ec, file, lineno, std::cout);
			num_errors++;
			continue;
		}
		auto it = op_name_to_family_opc.find(op_name);
		if (it == op_name_to_family_opc.end()) {
			ec = ErrorCode::InvalidOperation;
			print_ec(ec, file, lineno, std::cout);
			num_errors++;
			continue;
		}
		operation op = { op_name, it->second.first, it->second.second };
		std::vector<operand> operands;
		for (int i = 1; i < tokens.size();) {
			operands.push_back(parse_operand(tokens, i, prom_labels_used,
						ram_labels_rev, ec));
			if (ec != ErrorCode::Success) {
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				break;
			}
			if (tokens.size() > i) {
				if (tokens[i] != ",") {
					ec = ErrorCode::InvalidToken;
					print_ec(ec, file, lineno, std::cout);
					num_errors++;
					break;
				}
				if (tokens.size() == i + 1) {
					ec = ErrorCode::InvalidEndOfLine;
					print_ec(ec, file, lineno, std::cout);
					num_errors++;
					break;
				}
			}
			i++;
		}
		if (operands.size() > 3) {
			ec = ErrorCode::TooManyOperands;
			print_ec(ec, file, lineno, std::cout);
			num_errors++;
			continue;
		}
		if (ec != ErrorCode::Success) { continue; }
		op.op0 = operands.size() >= 1 ? operands[0] : operand{ operand::none_t };
		op.op1 = operands.size() >= 2 ? operands[1] : operand{ operand::none_t };
		op.op2 = operands.size() >= 3 ? operands[2] : operand{ operand::none_t };
		operations.push_back(op);
		location_of_operation.push_back(index);
	}

	std::vector<std::string> prom_labels_used_rev(prom_labels_used.size());
	
	for (auto [str, ind] : prom_labels_used) {
		prom_labels_used_rev[ind] = str;
	}

	for (int index = 0; index < operations.size(); index++) {
		operand *ops[3] = { &operations[index].op0, &operations[index].op1,
			&operations[index].op2 };
		for (operand *op : ops) {
			update_prom_label(*op, prom_labels, prom_labels_used_rev, ec);
			if (ec != ErrorCode::Success) {
				int i = location_of_operation[index];
				print_ec(ec, std::string(file_filename[i]), file_lineno[i],
						std::cout);
				num_errors++;
				continue;
			}
		}
	}

	ec = num_errors > 0 ? ErrorCode::GenericError : ErrorCode::Success;
	
	return operations;
}

void validate_and_assign_size(std::vector<operation> &operations,
		const std::vector<std::string_view> &file_filename,
		const std::vector<int> &file_lineno,
		const std::vector<int> &location_of_operation,
		uint8_t *const ROM, uint32_t &rom_size, ErrorCode &ec) {
	using AT = operand::type_t;
	// validation
	ec = ErrorCode::Success;
	int num_errors = 0;
	for (int index = 0; index < operations.size(); index++) {
		operation &oper = operations[index];
		const std::string file =
			std::string(file_filename[location_of_operation[index]]);
		const int lineno = file_lineno[location_of_operation[index]];
		operand &op0 = oper.op0;
		operand &op1 = oper.op1;
		operand &op2 = oper.op2;

		// 8 families:
		// ALU (0-2):
		//     opc %reg, %reg, %reg
		//     opc $imm, %reg, %reg
		//     opc %reg, $imm, %reg
		//     opc %reg, %reg
		//     opc $imm, %reg
		// BRANCH:
		//     opc .lab
		// MOV_IMM: (not emitted by parse_istream)
		//     opc $imm, %reg
		// FUNCTION:
		//     call .lab
		//     ret
		// HLT:
		//     hlt
		// MEM:
		//     lod $x(addr), %reg
		//     std %reg, $x(addr)
		// SP:
		//     opc %reg

		oper.valid = false;
		if (oper.family == op_family::ALU_ADD ||
				oper.family == op_family::ALU_LOG ||
				oper.family == op_family::ALU_BIT) {
			operand_arity arity = operand_arity::unary;
			uint8_t conjugate = -1;
			if (oper.family == op_family::ALU_ADD) {
				auto it = alu_add_op_info.find(oper.opc);
				if (it == alu_add_op_info.end()) {
					ec = ErrorCode::InternalError;
					print_ec(ec, file, lineno, std::cout);
					num_errors++;
					continue;
				}
				arity = it->second.first;
				conjugate = it->second.second;
			}
			if (oper.family == op_family::ALU_LOG) {
				auto it = alu_log_op_info.find(oper.opc);
				if (it == alu_log_op_info.end()) {
					ec = ErrorCode::InternalError;
					print_ec(ec, file, lineno, std::cout);
					num_errors++;
					continue;
				}
				arity = it->second.first;
				conjugate = it->second.second;
			}
			// ALU_BIT is always unary
			if (arity == operand_arity::unary ||
					(arity == operand_arity::any && op2.type == AT::none_t)) {
				// R->R or I->R
				if ((op0.type == AT::reg_t || op0.type == AT::imm_t) &&
						op1.type == AT::reg_t && op2.type == AT::none_t) {
					oper.valid = true;
					oper.size = 2 + (op0.type == AT::imm_t);
					if (op0.type == AT::imm_t &&
							oper.family == op_family::ALU_LOG &&
							oper.opc == 0b0100) {
						oper.family = op_family::MOV_IMM;
						oper.opc = 0;
						oper.size = 2;
						continue;
					}
					op2 = op1;
					op1.type = AT::reg_t; // treat it as R0->R or I0->R
					op1.reg = 0;
					continue;
				} else {
					ec = ErrorCode::InvalidOperand;
					print_ec(ec, file, lineno, std::cout);
					num_errors++;
					continue;
				}
			} else {
				// RR->R or IR->R or RI->R
				// 0R->R => R0->R and RI->R => IR->R
				// if src R == 0, 2 bytes
				if (op2.type != AT::reg_t) {
					ec = ErrorCode::InvalidOperand;
					print_ec(ec, file, lineno, std::cout);
					num_errors++;
					continue;
				}
				if (op0.type == AT::reg_t && op1.type == AT::imm_t) {
					oper.opc = conjugate;
					std::swap(op0, op1);
				}
				if (op0.type == AT::reg_t && op1.type == AT::reg_t
						&& op0.reg == 0) {
					oper.opc = conjugate;
					std::swap(op0, op1);
				}
				if ((op0.type == AT::reg_t || op0.type == AT::imm_t) &&
						op1.type == AT::reg_t && op2.type == AT::reg_t) {
					oper.valid = true;
					oper.size = (op0.type == AT::reg_t &&
						 op1.type == AT::reg_t && op1.reg == 0) ? 2 : 3;
					continue;
				} else {
					ec = ErrorCode::InvalidOperand;
					print_ec(ec, file, lineno, std::cout);
					num_errors++;
					continue;
				}
			}
			continue;
		}
		if (oper.family == op_family::BRANCH) {
			if (op0.type != AT::prom_t || op1.type != AT::none_t ||
					op2.type != AT::none_t) {
				ec = ErrorCode::InvalidOperand;
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			oper.valid = true;
			oper.size = 4;
			continue;
		}
		if (oper.family == op_family::MOV_IMM) {
			ec = ErrorCode::InternalError;
			print_ec(ec, file, lineno, std::cout);
			num_errors++;
			continue;
		}
		if (oper.family == op_family::FUNCTION) {
			if (oper.opc == 0) { // call
				if (op0.type != AT::prom_t || op1.type != AT::none_t ||
						op2.type != AT::none_t) {
					ec = ErrorCode::InvalidOperand;
					print_ec(ec, file, lineno, std::cout);
					num_errors++;
					continue;
				}
				oper.valid = true;
				oper.size = 4;
				continue;
			} else { // ret
				if (op0.type != AT::none_t || op1.type != AT::none_t ||
						op2.type != AT::none_t) {
					ec = ErrorCode::InvalidOperand;
					print_ec(ec, file, lineno, std::cout);
					num_errors++;
					continue;
				}
				oper.valid = true;
				oper.size = 1;
				continue;
			}
		}
		if (oper.family == op_family::HLT) {
			if (op0.type != AT::none_t || op1.type != AT::none_t ||
					op2.type != AT::none_t) {
				ec = ErrorCode::InvalidOperand;
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			oper.valid = true;
			oper.size = 1;
			continue;

		}
		if (oper.family == op_family::MEM) {
			if (oper.opc == 1) { // str
				std::swap(op0, op1); // canonicalization
			}
			if (op0.type != AT::addr_t || op1.type != AT::reg_t ||
					op2.type != AT::none_t) {
				ec = ErrorCode::InvalidOperand;
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			oper.valid = true;
			if (op0.addr.type == operand::RR) {
				oper.size = 3;
				if (op0.addr.off < -8 || op0.addr.off > 7) {
					oper.valid = false;
					ec = ErrorCode::AddressOffsetOutOfRange;
					print_ec(ec, file, lineno, std::cout);
					num_errors++;
					continue;
				}
			} else if (op0.addr.type == operand::II) {
				oper.size = 4;
				op0.addr.imm_off += op0.addr.off;
			} else if (op0.addr.type == operand::SP) {
				oper.size = (op0.addr.off >= -8 &&
						op0.addr.off <= 7) ? 2 : 3;
				if (op0.addr.off < -2048 || op0.addr.off > 2047) {
					oper.valid = false;
					ec = ErrorCode::AddressOffsetOutOfRange;
					print_ec(ec, file, lineno, std::cout);
					num_errors++;
					continue;
				}
			}
			continue;
		}
		if (oper.family == op_family::SP) {
			if (op0.type != AT::reg_t || op1.type != AT::none_t ||
					op2.type != AT::none_t) {
				ec = ErrorCode::InvalidOperand;
				print_ec(ec, file, lineno, std::cout);
				num_errors++;
				continue;
			}
			oper.valid = true;
			oper.size = 2;
		}
	}

	if (num_errors > 0) {
		ec = num_errors == 0 ? ErrorCode::Success : ErrorCode::GenericError;
		return;
	}

	std::vector<uint32_t> jmp_offsets;
	for (int index = 0; index < operations.size(); index++ ) {
		operation &oper = operations[index];

		if (!oper.valid) { oper.size = 0; }

		jmp_offsets.push_back(index == 0 ?
				0 : jmp_offsets[index-1] + operations[index-1].size);
	}
	jmp_offsets.push_back(jmp_offsets.back() + operations.back().size);


	for (int index = 0; index < operations.size(); index++ ) {
		operation &oper = operations[index];
		const std::string file =
			std::string(file_filename[location_of_operation[index]]);
		const int lineno = file_lineno[location_of_operation[index]];
		operand &op0 = oper.op0;
		operand &op1 = oper.op1;
		operand &op2 = oper.op2;

		if (!oper.valid) { continue; }

		if (oper.size + rom_size > 0x100'0000) {
			ec = ErrorCode::RomOverflow;
			print_ec(ec, file, lineno, std::cout);
			num_errors++;
			return;
		}

		if (oper.family == op_family::ALU_ADD ||
				oper.family == op_family::ALU_LOG ||
				oper.family == op_family::ALU_BIT) {
			uint8_t header = 0b0000'0000;
			if (oper.family == op_family::ALU_LOG) {
				header = 0b0100'0000;
			} else if (oper.family == op_family::ALU_BIT) {
				header = 0b1000'0000;
			}
			if (op0.type == AT::imm_t) {
				header |= 0b0001'0000;
			}
			if (op1.reg == 0) {
				header |= 0b0010'0000;
			}
			header |= oper.opc;
			uint8_t ni = (header >> 4) & 0x3;
			ROM[rom_size++] = header;
			if (ni == 0) {
				ROM[rom_size++] = (op2.reg << 4) | op0.reg;
				ROM[rom_size++] = op1.reg << 4;
			} else if (ni == 1) {
				ROM[rom_size++] = (op2.reg << 4) | op1.reg;
				ROM[rom_size++] = op0.imm;
			} else {
				ROM[rom_size++] = (op2.reg << 4) | op0.reg;
			}
		}
		if (oper.family == op_family::BRANCH) {
			uint8_t header = 0b1110'0000;
			header |= oper.opc;
			uint32_t target = jmp_offsets[op0.prom_label];
			ROM[rom_size++] = header;
			ROM[rom_size++] = target >> 16;
			ROM[rom_size++] = target >> 8;
			ROM[rom_size++] = target & 0xFF;
		}
		if (oper.family == op_family::MOV_IMM) {
			uint8_t header = 0b1100'0000;
			header |= op1.reg;
			ROM[rom_size++] = header;
			ROM[rom_size++] = op0.imm;
		}
		if (oper.family == op_family::FUNCTION) {
			uint8_t header = 0b1101'0000;
			header |= oper.opc; // if it works, it works
			ROM[rom_size++] = header;
			if (oper.opc == 0) {
				uint32_t target = jmp_offsets[op0.prom_label];
				ROM[rom_size++] = target >> 16;
				ROM[rom_size++] = target >> 8;
				ROM[rom_size++] = target & 0xFF;
			}
		}
		if (oper.family == op_family::SP) {
			uint8_t header = 0b1101'0100;
			header |= oper.opc;
			ROM[rom_size++] = header;
			ROM[rom_size++] = op0.reg << 4;
		}
		if (oper.family == op_family::HLT) {
			uint8_t header = 0b1101'0111;
			ROM[rom_size++] = header;
		}
		if (oper.family == op_family::MEM) {
			uint8_t header = 0b1101'1000;
			header |= oper.opc;
			if (op0.addr.type == operand::RR) {
				ROM[rom_size++] = header;
				ROM[rom_size++] = (op1.reg << 4) | (op0.addr.off & 0x0F);
				ROM[rom_size++] = (op0.addr.reg_hi << 4) | op0.addr.reg_lo;
			} else if (op0.addr.type == operand::II) {
				header |= 0b0000'0100;
				ROM[rom_size++] = header;
				ROM[rom_size++] = op1.reg << 4;
				ROM[rom_size++] = op0.addr.imm_off >> 8;
				ROM[rom_size++] = op0.addr.imm_off & 0xFF;
			} else if (op0.addr.off >= -8 && op0.addr.off <= 7) {
				header |= 0b0000'0010;
				ROM[rom_size++] = header;
				ROM[rom_size++] = (op1.reg << 4) | (op0.addr.off & 0x0F);
			} else {
				header |= 0b0000'0110;
				ROM[rom_size++] = header;
				ROM[rom_size++] = (op1.reg << 4) | (op0.addr.off & 0x0F);
				ROM[rom_size++] = (op0.addr.off >> 4) & 0xFF;
			}
		}
	}

	ec = num_errors == 0 ? ErrorCode::Success : ErrorCode::GenericError;
}




int assemble_is(uint8_t *ROM, uint8_t *RAM, uint32_t &rom_size,
		uint32_t &ram_size, std::istream &is, std::string filename) {
	std::memset(ROM, 0, 0x100'0000);
	std::memset(RAM, 0, 0x1'0000);
	rom_size = 0;
	ram_size = 0;

	std::vector<std::string> file_line;
	std::vector<std::string_view> file_filename;
	std::vector<int> file_lineno;
	std::vector<std::vector<std::string_view>> file_tokens;
	std::vector<section> file_section;

	std::unordered_map<std::string, uint32_t> prom_labels;
	std::vector<int> location_of_operation;

	ErrorCode ec = ErrorCode::Success;

	bool all_success = true;

	// what an invokation!
	std::vector<operation> operations = parse_istream(is, RAM, ram_size,
			file_line, file_filename, file_lineno, file_tokens, file_section,
			prom_labels, filename, location_of_operation, ec
			);
	if (ec != ErrorCode::Success) {
		all_success = false;
	}

	validate_and_assign_size(operations, file_filename, file_lineno, 
			location_of_operation, ROM, rom_size, ec);

	if (ec != ErrorCode::Success) {
		all_success = false;
	}

	return all_success ? 0 : 1;
}









