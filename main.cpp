#include <pwd.h>
#include <unistd.h>
#include <string.h>
#include <sys/wait.h>
#include <stdlib.h>

#include <iostream>
#include <string>
#include <vector>
#include <filesystem>
#include <stdexcept>
#include <map>

#include "ext/toml.hpp"

#include "lib/sha256.h"

// Relative to $HOME
#define RECIPES_CONFIG ".config/cheff/recipes/"
#define RECIPES_LOCAL ".local/share/cheff/recipes/"
#define INSTALL_SCRIPT_SANDBOX ".local/share/cheff/sandbox/"
#define HASH_DIR ".local/share/cheff/hash/"

std::filesystem::path get_home_dir() {
	struct passwd *user_entry = getpwuid(getuid());

	if (user_entry == nullptr || user_entry->pw_dir == nullptr) {
		throw std::runtime_error("Couldn't find user's home directory.");
	}

	return user_entry->pw_dir;
}

std::vector<std::filesystem::path> get_file_paths_in_dir(std::filesystem::path dir) {
	std::vector<std::filesystem::path> result = {};

	for (auto const& dir_entry : std::filesystem::directory_iterator{dir}) {
		result.push_back(dir_entry.path());
	}

	return result;
}

std::vector<std::filesystem::path> get_recipe_file_paths() {
	const std::filesystem::path home_path = get_home_dir();
	const std::filesystem::path recipes_config = home_path / RECIPES_CONFIG;

	return get_file_paths_in_dir(recipes_config);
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

std::filesystem::path find_recipe(std::string program_name) {
	std::vector<std::filesystem::path> recipe_files = get_recipe_file_paths();

	for (std::filesystem::path recipe : recipe_files) {
		if (recipe.filename() == program_name || recipe.filename() == program_name + ".toml") {
			return recipe;
		}
	}

	return {};
}

int run_script(std::filesystem::path work_dir, std::string script) {

	if (std::filesystem::is_directory(work_dir)) {
		std::filesystem::remove_all(work_dir);
	}

	std::filesystem::create_directories(work_dir);

	pid_t c_pid = fork();

	if (c_pid == -1) {
		std::perror("fork");
		return -1;
	}

	if (c_pid == 0) {
		//child process
		chdir(work_dir.c_str());

		char* args[] = {
			const_cast<char*>("bash"),
			const_cast<char*>("-c"),
			const_cast<char*>(script.c_str()),
			nullptr
		};
		execvp("bash", args);
		std::perror("execvp");
		_exit(127);
	}

	int status;
	waitpid(c_pid, &status, 0);

	std::cout << "\n-------------------\n| Script finished |\n-------------------\n\n";

	return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

std::string file_to_string(std::filesystem::path path) {

	std::ifstream file(path, std::ios::in);

	if (!file.is_open()) {
		return {};
	}

	const auto size = std::filesystem::file_size(path);
	std::string result(size, '\0');

	file.read(result.data(), size);

	return result;
}

std::string create_file_hash(std::filesystem::path path) {
	return sha256(file_to_string(path));
}

int install(std::string program_name, std::filesystem::path recipe_path) {
	toml::table tbl = parse_file(recipe_path);

	if (!tbl.get("install")) {
		std::cout << "Install script for program " << program_name << " not found";
		return 1;
	}

	std::string install_script = *tbl["install"].value<std::string>();

	std::vector<std::filesystem::path> keep_paths;
	auto keep_array = tbl["keep"];

	if (toml::array* arr = keep_array.as_array())
	{
		for (const toml::node& elem : *arr) {
			if (!elem.is_string()) {
				continue;
			}

			keep_paths.push_back(*elem.value<std::string>());
		}
	}

	std::filesystem::path home_dir = get_home_dir();

	std::filesystem::path work_dir = home_dir / INSTALL_SCRIPT_SANDBOX / program_name;

	if (run_script(work_dir, install_script) == -1) {
		if (std::filesystem::is_directory(work_dir)) {
			std::filesystem::remove_all(work_dir);
		}

		return -1;
	}

	char temp[] = "/tmp/cheffXXXXXX";
	std::filesystem::path tmp = mkdtemp(temp);
	for (auto path : keep_paths) {
		if (!std::filesystem::exists(work_dir / path)) {
			std::cout << program_name << ": file/directory " << path << " doesn't exist. Skipping...\n";
			continue;
		}

		std::filesystem::create_directories(tmp / path.parent_path());
		std::filesystem::copy(work_dir / path, tmp / path.parent_path() / path.filename(), std::filesystem::copy_options::recursive);
	}
	
	std::filesystem::remove_all(work_dir);
	std::filesystem::copy(tmp, work_dir, std::filesystem::copy_options::recursive);
	std::filesystem::remove_all(tmp);
	
	std::filesystem::create_directories(home_dir / RECIPES_LOCAL);
	if (std::filesystem::exists(home_dir / RECIPES_LOCAL / program_name)) {
		std::filesystem::remove_all(home_dir / RECIPES_LOCAL / program_name);
	}
	std::filesystem::copy(recipe_path, home_dir / RECIPES_LOCAL / program_name);

	std::string recipe_hash = create_file_hash(home_dir / RECIPES_LOCAL / program_name);
	std::filesystem::create_directories(home_dir / HASH_DIR);
	std::ofstream hash(home_dir / HASH_DIR / program_name);
	hash << recipe_hash.c_str();

	return 0;
}

int main(int argc, char **argv) {
	if (argc == 1) {
		std::cout << "Usage: cheff [i|install | u|uninstall | s|sync] [*|PROGRAM_NAME]\n";
		return 0;
	}

	if (strcmp(argv[1], "install") == 0 || strcmp(argv[1], "i") == 0) {
		if (argc == 2) {
			std::cout << "You need to specify which program to install (type * to install all programs)\n";
			return 1;
		}

		std::vector<std::filesystem::path> recipe_paths;

		for (size_t i = 2; i < (size_t)argc; i++) {
			std::filesystem::path current_recipe_path = find_recipe(argv[2]);

			if (current_recipe_path.empty()) {
				std::cout << "No recipe for program " << argv[2] << " found in ~/" << RECIPES_CONFIG << '\n';
				return 1;
			}

			recipe_paths.push_back(current_recipe_path);
		}

		for (size_t i = 2; i < (size_t)argc; i++) {
			install(argv[i], recipe_paths[i-2]);
		}
	}
	else if (strcmp(argv[1], "uninstall") == 0 || strcmp(argv[1], "u") == 0) {
		if (argc == 2) {
			std::cout << "You need to specify which program to uninstall\n";
		}
	}
	else if (strcmp(argv[1], "sync") == 0 || strcmp(argv[1], "s") == 0) {
		
	}

	return 0;
}
