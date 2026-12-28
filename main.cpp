#include <pwd.h>
#include <unistd.h>

#include <iostream>
#include <string>
#include <vector>
#include <filesystem>
#include <stdexcept>
#include <map>

#include "ext/toml.hpp"

// Relative to $HOME
#define RECIPES_CONFIG ".config/cheff/recipes/"
#define RECIPES_LOCAL ".local/share/cheff/recipes"

std::filesystem::path get_home_dir() {
	struct passwd *user_entry = getpwuid(getuid());

	if (user_entry == nullptr || user_entry->pw_dir == nullptr) {
		throw std::runtime_error("Couldn't find user's home directory.");
	}

	return user_entry->pw_dir;
}

std::vector<std::filesystem::path> get_recipe_file_paths() {
	const std::filesystem::path home_path = get_home_dir();
	const std::filesystem::path recipes_config = home_path / RECIPES_CONFIG;

	std::vector<std::filesystem::path> result = {};

	for (auto const& dir_entry : std::filesystem::directory_iterator{recipes_config}) {
		result.push_back(dir_entry.path());
	}

	return result;
}

toml::table parse_file(std::filesystem::path file_path) {
	toml::table tbl;

	try {
		tbl = toml::parse_file(file_path.c_str());
	}
	catch (const toml::parse_error& err) {

		std::cerr << "Parsing failed:\n" << err << "\n";
		return {};
	}

	return tbl;
}

int main() {
	std::vector<std::filesystem::path> recipe_files = get_recipe_file_paths();


	return 0;
}
