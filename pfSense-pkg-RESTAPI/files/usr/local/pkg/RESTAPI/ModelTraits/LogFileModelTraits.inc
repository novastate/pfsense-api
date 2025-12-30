<?php

namespace RESTAPI\ModelTraits;

use RESTAPI\Core\Command;
use RESTAPI\Responses\NotAcceptableError;
use RESTAPI\Responses\NotFoundError;
use RESTAPI\Responses\ValidationError;

/**
 * Defines a set of traits that are intended to be used by Models to read, decompress and process log files.
 */
trait LogFileModelTraits {
    /**
     * @var int Maximum file size in bytes that can be read (100MB).
     * Files larger than this will be rejected to prevent memory exhaustion.
     */
    private const MAX_LOG_FILE_SIZE = 104857600;

    /**
     * @var int Maximum number of lines to read from all log files combined.
     * This prevents memory exhaustion when reading many rotated log files.
     */
    private const MAX_LOG_LINES = 100000;

    /**
     * Checks if a given log file exists.
     * @param string $filepath The path to the log file.
     * @throws NotFoundError If the log file does not exist.
     */
    private function check_file_exists(string $filepath): void {
        # Check if the file exists
        if (!file_exists($filepath)) {
            throw new NotFoundError(
                message: "The log file at $filepath does not exist.",
                response_id: 'LOG_FILE_TRAITS_FILE_NOT_FOUND',
            );
        }
    }

    /**
     * Checks if a log file exceeds the maximum allowed size.
     * @param string $filepath The path to the log file.
     * @throws ValidationError If the file size exceeds the maximum allowed size.
     */
    private function check_file_size(string $filepath): void {
        $filesize = filesize($filepath);
        if ($filesize > self::MAX_LOG_FILE_SIZE) {
            $max_size_mb = self::MAX_LOG_FILE_SIZE / 1048576;
            $actual_size_mb = round($filesize / 1048576, 2);
            throw new ValidationError(
                message: "The log file at $filepath is too large ({$actual_size_mb}MB). Maximum allowed size is {$max_size_mb}MB. " .
                    'Consider reducing log file size limits in Status → System Logs → Settings.',
                response_id: 'LOG_FILE_TRAITS_FILE_TOO_LARGE',
            );
        }
    }

    /**
     * Reads a given log file with no compression and returns the contents as an array of lines.
     * Uses streaming to avoid loading the entire file into memory at once.
     * @param string $filepath The path to the log file.
     * @param int $max_lines Maximum number of lines to read (0 for unlimited up to MAX_LOG_LINES).
     * @return array An array of log file contents.
     */
    private function read_uncompressed_log(string $filepath, int $max_lines = 0): array {
        # Check if the file exists and is within size limits
        $this->check_file_exists($filepath);
        $this->check_file_size($filepath);

        # Use streaming approach to read file line by line
        $lines = [];
        $handle = fopen($filepath, 'r');
        if ($handle === false) {
            return [];
        }

        $limit = $max_lines > 0 ? $max_lines : self::MAX_LOG_LINES;
        $count = 0;

        while (($line = fgets($handle)) !== false && $count < $limit) {
            $line = rtrim($line, "\r\n");
            if ($line !== '') {
                $lines[] = $line;
                $count++;
            }
        }

        fclose($handle);
        return $lines;
    }

    /**
     * Decompresses a bzip2 compressed log file and returns the contents as an array of lines.
     * @param string $filepath The path to the log file.
     * @param int $max_lines Maximum number of lines to read (0 for unlimited up to MAX_LOG_LINES).
     * @return array An array of log file contents.
     */
    private function read_bzip2_log(string $filepath, int $max_lines = 0): array {
        # Check if the file exists and is within size limits
        $this->check_file_exists($filepath);
        $this->check_file_size($filepath);

        # Use streaming approach with bzopen for memory efficiency
        $lines = [];
        $handle = bzopen($filepath, 'r');
        if ($handle === false) {
            return [];
        }

        $limit = $max_lines > 0 ? $max_lines : self::MAX_LOG_LINES;
        $count = 0;
        $buffer = '';

        while (!feof($handle) && $count < $limit) {
            $chunk = bzread($handle, 8192);
            if ($chunk === false) {
                break;
            }
            $buffer .= $chunk;

            # Extract complete lines from the buffer
            while (($pos = strpos($buffer, "\n")) !== false && $count < $limit) {
                $line = rtrim(substr($buffer, 0, $pos), "\r\n");
                $buffer = substr($buffer, $pos + 1);
                if ($line !== '') {
                    $lines[] = $line;
                    $count++;
                }
            }
        }

        # Handle any remaining content in buffer
        if ($buffer !== '' && $count < $limit) {
            $line = rtrim($buffer, "\r\n");
            if ($line !== '') {
                $lines[] = $line;
            }
        }

        bzclose($handle);
        return $lines;
    }

    /**
     * Decompresses a gzip compressed log file and returns the contents as an array of lines.
     * @param string $filepath The path to the log file.
     * @param int $max_lines Maximum number of lines to read (0 for unlimited up to MAX_LOG_LINES).
     * @return array An array of log file contents.
     */
    private function read_gzip_log(string $filepath, int $max_lines = 0): array {
        # Check if the file exists and is within size limits
        $this->check_file_exists($filepath);
        $this->check_file_size($filepath);

        # Use streaming approach with gzopen for memory efficiency
        $lines = [];
        $handle = gzopen($filepath, 'r');
        if ($handle === false) {
            return [];
        }

        $limit = $max_lines > 0 ? $max_lines : self::MAX_LOG_LINES;
        $count = 0;

        while (!gzeof($handle) && $count < $limit) {
            $line = gzgets($handle);
            if ($line === false) {
                break;
            }
            $line = rtrim($line, "\r\n");
            if ($line !== '') {
                $lines[] = $line;
                $count++;
            }
        }

        gzclose($handle);
        return $lines;
    }

    /**
     * Decompresses a xz compressed log file and returns the contents as an array of lines.
     * @param string $filepath The path to the log file.
     * @param int $max_lines Maximum number of lines to read (0 for unlimited up to MAX_LOG_LINES).
     * @return array An array of log file contents.
     */
    private function read_xz_log(string $filepath, int $max_lines = 0): array {
        # Check if the file exists and is within size limits
        $this->check_file_exists($filepath);
        $this->check_file_size($filepath);

        # Run xz to read the compressed file with head to limit lines
        $limit = $max_lines > 0 ? $max_lines : self::MAX_LOG_LINES;
        $xz_decompress = new Command('xz -dc ' . escapeshellarg($filepath) . ' | head -n ' . $limit);

        # Split output into lines and filter empty ones
        $lines = explode(PHP_EOL, $xz_decompress->output);
        return array_values(array_filter($lines, fn($line) => $line !== ''));
    }

    /**
     * Gather all log filepaths for a given base log.
     * @param string $base_log The base log file path.
     * @return array An array of all log file paths for the given base log.
     */
    private function gather_log_filepaths(string $base_log): array {
        # Variables
        $log_filepaths = [];

        # Gather all log file paths
        foreach (glob($base_log . '*') as $log_filepath) {
            $log_filepaths[] = $log_filepath;
        }

        # Reverse the array so the oldest logs are read first
        return array_reverse($log_filepaths);
    }

    /**
     * Reads all available logs for a given base log file path and returns the contents as an array of lines. Warning:
     * This will include rotated logs, including compressed logs which may have a performance impact.
     * @note zstd compressed logs are not supported.
     * @param string $base_log The base log file path.
     * @return array An array of all log file contents for the given base log.
     */
    public function read_log(string $base_log): array {
        # Variables
        $log_contents = [];
        $remaining_lines = self::MAX_LOG_LINES;

        # Ensure the base log file exists
        $this->check_file_exists($base_log);

        # Gather all log file paths
        $log_filepaths = $this->gather_log_filepaths($base_log);

        # Read each log file, tracking remaining line budget
        foreach ($log_filepaths as $log_filepath) {
            # Stop if we've reached the line limit
            if ($remaining_lines <= 0) {
                break;
            }

            # For uncompressed rotated logs, remove numeric extension to use the correct method to read it below
            $log_filepath_normalized = preg_replace('/\.\d+$/', '', $log_filepath);

            # Determine the log file type and add the contents of the log file to the log contents array
            try {
                $file_lines = match (pathinfo($log_filepath_normalized, PATHINFO_EXTENSION)) {
                    'bz2' => $this->read_bzip2_log($log_filepath, $remaining_lines),
                    'gz' => $this->read_gzip_log($log_filepath, $remaining_lines),
                    'xz' => $this->read_xz_log($log_filepath, $remaining_lines),
                    'log' => $this->read_uncompressed_log($log_filepath, $remaining_lines),
                    default => throw new NotAcceptableError(
                        message: "The log file at $log_filepath has an unsupported file extension.",
                        response_id: 'LOG_FILE_TRAITS_UNSUPPORTED_LOG_FILE_EXTENSION',
                    ),
                };

                $log_contents = array_merge($log_contents, $file_lines);
                $remaining_lines -= count($file_lines);
            } catch (ValidationError $e) {
                # Skip files that are too large and continue with other files
                # The error will be logged but won't stop reading other log files
                continue;
            }
        }

        # Clear out empty array elements and reindex the array
        $log_contents = array_filter($log_contents);
        $log_contents = array_values($log_contents);

        # Map the log contents so each entry is an object with a 'text' property
        return array_map(fn($line) => ['text' => $line], $log_contents);
    }
}
