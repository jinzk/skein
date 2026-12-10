#ifndef SKI_MYSQL_HEADERS_H
#define SKI_MYSQL_HEADERS_H

/* Keep the MySQL client include portable between CMake builds (which pass an
 * explicit include directory) and source-native module builds (which only see
 * the module source tree). */
#if defined(__has_include)
#if __has_include(<mysql/mysql.h>)
#include <mysql/mysql.h>
#define SKI_MYSQL_HEADERS_FOUND 1
#elif __has_include(<mariadb/mysql.h>)
#include <mariadb/mysql.h>
#define SKI_MYSQL_HEADERS_FOUND 1
#elif __has_include(<mysql.h>)
#include <mysql.h>
#define SKI_MYSQL_HEADERS_FOUND 1
#endif
#else
#include <mysql/mysql.h>
#define SKI_MYSQL_HEADERS_FOUND 1
#endif

#ifndef SKI_MYSQL_HEADERS_FOUND
#error "MySQL/MariaDB client headers not found; install libmysqlclient-dev or libmariadb-dev"
#endif

#endif
