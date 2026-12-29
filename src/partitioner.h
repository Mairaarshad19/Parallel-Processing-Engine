// Splits the list of files between the worker processes.
#pragma once

#include <vector>

#include "file_scanner.h"
#include "types.h"

// Returns one group of files per worker.
//
// If there are fewer files than workers, only as many groups as files are
// returned (no worker gets an empty list). With no files the result is empty.
//
//   count: files are dealt out like cards, so every worker gets the same
//          number of files (give or take one).
//   size:  balances the total bytes. The biggest file goes first to the worker
//          that currently has the least data, so one worker does not end up
//          with all the large files.
std::vector<std::vector<FileInfo>> partition_files(const std::vector<FileInfo>& files,
                                                   int workers, PartitionStrategy strategy);
