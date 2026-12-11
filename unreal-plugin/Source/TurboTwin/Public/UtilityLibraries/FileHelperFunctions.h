// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "IDesktopPlatform.h"
#include "DesktopPlatformModule.h"
#include "Misc/Paths.h"
#include "GenericPlatform/GenericPlatformFile.h"
#include "HAL/FileManagerGeneric.h"

#include "FileHelperFunctions.generated.h"

/**
 * 
 */
UCLASS()
class TURBOTWIN_API UFileHelperFunctions : public UBlueprintFunctionLibrary {
	GENERATED_BODY()

public:

	/**
	 * Opens a directory selection dialog and returns the selected directory path.
	 * @return The selected directory path as a string.
	 */
	UFUNCTION(BlueprintCallable, Category = "File Directory Utility")
	static FString OpenDirectoryDialog();

	/**
	 * Opens a file selection dialog and returns the selected file path.
	 * @return The selected file path as a string.
	 */
	UFUNCTION(BlueprintCallable, Category = "File Directory Utility")
	static FString OpenFileDialog();

	/**
	 * Creates a directory at the specified path.
	 * @param Directory The path of the directory to create.
	 * @return True if the directory was successfully created, false otherwise.
	 */
	UFUNCTION(BlueprintCallable, Category = "File Directory Utility")
	static bool CreateDirectory(const FString& Directory);

	/**
	 * Saves content to a file on disk.
	 * @param FileName The name of the file to save.
	 * @param FileContent The content to save in the file.
	 * @return True if the file was successfully saved, false otherwise.
	 */
	UFUNCTION(BlueprintCallable, Category = "File Directory Utility")
	static bool SaveFileToDisk(const FString& FileName, const FString& FileContent);

	/**
	 * Copies the contents of one directory to another.
	 * @param FromDir The source directory path.
	 * @param ToDir The destination directory path.
	 * @return True if the directory was successfully copied, false otherwise.
	 */
	UFUNCTION(BlueprintCallable, Category = "File Directory Utility")
	static bool CopyDirectory(const FString& FromDir, const FString& ToDir);

	/**
	 * Copies a file from one location to another.
	 * @param From The source file path.
	 * @param To The destination file path.
	 * @return True if the file was successfully copied, false otherwise.
	 */
	UFUNCTION(BlueprintCallable, Category = "File Directory Utility")
	static bool CopyFile(const FString& From, const FString& To);

	/**
	 * Deletes the contents of a directory.
	 * @param Directory The path of the directory to clean up.
	 * @return True if the directory contents were successfully deleted, false otherwise.
	 */
	UFUNCTION(BlueprintCallable, Category = "File Directory Utility")
	static bool DeleteDirectoryContents(const FString& Directory);

	/**
	 * Checks if a file exists at the specified path.
	 * @param FilePath The path of the file to check.
	 * @return True if the file exists, false otherwise.
	 */
	UFUNCTION(BlueprintCallable, Category = "File Directory Utility")
	static bool CheckFileExists(const FString& FilePath);

	/**
	 * Checks if a directory exists at the specified path.
	 * @param FilePath The path of the directory to check.
	 * @return True if the directory exists, false otherwise.
	 */
	UFUNCTION(BlueprintCallable, Category = "File Directory Utility")
	static bool CheckDirectoryExists(const FString& FilePath);

	/**
	 * Deletes a file at the specified path.
	 * @param FilePath The path of the file to delete.
	 * @return True if the file was successfully deleted, false otherwise.
	 */
	UFUNCTION(BlueprintCallable, Category = "File Directory Utility")
	static bool DeleteFile(const FString& FilePath);

	/**
	 * Deletes a directory at the specified path.
	 * @param FilePath The path of the directory to delete.
	 * @return True if the directory was successfully deleted, false otherwise.
	 */
	UFUNCTION(BlueprintCallable, Category = "File Directory Utility")
	static bool DeleteDirectory(const FString& FilePath);

	/**
	 * Reads the content of a file as a string.
	 * @param FilePath The path of the file to read.
	 * @param FileContent The output content of the file
	 * @return True if the file was successfully read, false otherwise.
	 */
	UFUNCTION(BlueprintCallable, Category = "File Directory Utility")
	static bool ReadFileContent(const FString& FilePath, FString& FileContent);

	/**
	* Saves a string to a file with options to create the file if it doesn't exist and to override the file if it does exist.
	* @param FilePath The path of the file to save.
	* @param FileContent The content to write to the file.
	* @param bCreateIfNotExists Whether to create the file if it doesn't exist.
	* @param bOverrideIfExists Whether to override the file if it already exists.
	* @return True if the file was successfully saved, false otherwise.
	*/
	UFUNCTION(BlueprintCallable, Category = "File Directory Utility")
	static bool SaveStringToFile(const FString& FilePath, const FString& FileContent, bool bCreateIfNotExists = true, bool bOverrideIfExists = true);


	/**
	 * Moves a file from one location to another.
	 * @param From The source file path.
	 * @param To The destination file path.
	 * @return True if the file was successfully moved, false otherwise.
	 */
	UFUNCTION(BlueprintCallable, Category = "File Directory Utility")
	static bool MoveFile(const FString& From, const FString& To);

	/**
	 * Moves the contents of one directory to another.
	 * @param FromDir The source directory path.
	 * @param ToDir The destination directory path.
	 * @return True if the directory was successfully moved, false otherwise.
	 */
	UFUNCTION(BlueprintCallable, Category = "File Directory Utility")
	static bool MoveDirectory(const FString& FromDir, const FString& ToDir);

	/**
	 * Gets the list of files and directories within a specified directory.
	 * @param Directory The path of the directory.
	 * @param OutItems The list of files and directories within the directory.
	 * @return True if the contents were successfully retrieved, false otherwise.
	 */
	UFUNCTION(BlueprintCallable, Category = "File Directory Utility")
	static bool GetDirectoryContents(const FString& Directory, TArray<FString>& OutItems);

	/**
	 * Gets the size of a file.
	 * @param FilePath The path of the file.
	 * @return The size of the file in bytes.
	 */
	UFUNCTION(BlueprintCallable, Category = "File Directory Utility")
	static int64 GetFileSize(const FString& FilePath);
	
};
