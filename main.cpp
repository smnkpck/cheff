#include <pwd.h>
#include <unistd.h>

#include <print>
#include <iostream>
#include <string>
#include <vector>
#include <filesystem>
#include <stdexcept>
#include <map>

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

bool skip_comment_line(FILE **file) {
	char ch;
	while ((ch = fgetc(*file)) != '\n') {
		if (feof(*file)) return false;
	}

	return true;
}

std::map<std::string,std::string> get_items_from_file(std::string file_path) {
	if(file_path.empty()) return {};

	FILE *file = fopen(file_path.c_str(), "r");

	if (file == nullptr) {
		std::print("Couldn't open file {}\n", file_path);
		return {};
	}

	bool in_item = false;

	std::map<std::string,std::string> items;

	std::string current_data;
	std::string current_key;

	while (!feof(file)) {
		char ch = fgetc(file);

		if (ch == '#') {
			if (!skip_comment_line(&file)) return {};

			continue;
		}

		if (in_item) {
			if (ch == '}') {
				in_item = false;

				items[current_key] = current_data;
				current_key = "";
				current_data = "";

				continue;
			}

			current_data.push_back(ch);
		}
		else {
			if (ch == ' ' || ch == '\n') {
				continue;
			}
			else if (ch == '{') {
				in_item = true;
				continue;
			}

			current_key.push_back(ch);
		}
	}

	return items;
}

int main() {
	std::vector<std::filesystem::path> recipe_files = get_recipe_file_paths();

	if (recipe_files.empty()) return 1;

	std::print("{}\n", recipe_files[0].c_str());

	std::map<std::string,std::string> items = get_items_from_file(recipe_files[0]);


	for (const auto& [key, val] : items) {
		std::print("{}\n", key);
	}

	return 0;
}
