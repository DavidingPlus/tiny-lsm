#include <asio.hpp>
#include <asio/ts/buffer.hpp>
#include <asio/ts/internet.hpp>
#include <iostream>
#include <memory>
#include <string>
#include <vector>
#include <csignal>
// 假设这些头文件和实现已经存在，并且与您的 Muduo 版本兼容
#include "redis_wrapper/redis_wrapper.h"
#include "../include/handler.h"

asio::io_context *g_io_context = nullptr;

void signalHandler(int sig)
{
    if (g_io_context)
    {
        g_io_context->stop();
    }
}

// 简单的日志宏，替代 Muduo 的 LOG_INFO
#define ASYNC_REDIS_SERVER_LOG_INFO(msg) \
    std::cout << "[INFO] " << msg << std::endl;
#define ASYNC_REDIS_SERVER_LOG_DEBUG( \
    msg) /* std::cout << "[DEBUG] " << msg << std::endl; */ // 在发布版本中可以注释掉

using asio::ip::tcp;

// 每个客户端连接的会话类
class RedisSession : public std::enable_shared_from_this<RedisSession>
{

public:

    RedisSession(tcp::socket socket, RedisWrapper &redisDb)
        : m_socket(std::move(socket))
        , m_redis(redisDb)
    {
    }

    void start()
    {
        ASYNC_REDIS_SERVER_LOG_INFO(
            "Connection from " << m_socket.remote_endpoint().address().to_string()
                               << ":" << m_socket.remote_endpoint().port());
        doRead();
    }

private:

    void doRead()
    {
        auto self(shared_from_this());
        asio::async_read_until(
            m_socket, m_buffer, "\r\n",
            [this, self](const asio::error_code &ec,
                         std::size_t bytesTransferred)
            {
                if (!ec)
                {
                    // 读取请求的完整内容，可能包含多行
                    std::istream is(&m_buffer);
                    std::string requestLine;
                    std::getline(is, requestLine); // 读取第一行，例如 "*3" 或 "PING"
                    requestLine += "\r\n";         // getline 会去除换行符，Redis协议需要

                    // 对于PING，特殊处理，避免后续解析错误
                    if (requestLine == "PING\r\n")
                    {
                        std::string response = "+PONG\r\n";
                        doWrite(response);
                        return; // PONG命令只有一行
                    }

                    // 尝试解析数组的元素数量
                    if (requestLine.length() < 2 || requestLine[0] != '*')
                    {
                        doWrite("-ERR Protocol error: expected '*'\r\n");
                        return;
                    }

                    int numElements = 0;
                    try
                    {
                        numElements = std::stoi(requestLine.substr(1));
                    }
                    catch (const std::exception &e)
                    {
                        doWrite("-ERR Protocol error: invalid number of elements\r\n");
                        return;
                    }

                    // 继续读取剩余的批量字符串数据
                    std::string full_request = requestLine;
                    for (int i = 0; i < numElements * 2;
                         ++i)
                    { // 每个元素有两个部分：长度行和数据行
                        if (m_buffer.size() == 0)
                        { // 需要更多数据
                            // 确保缓冲区有足够的数据来读取完整的请求
                            // 这是一种简化的处理方式，实际生产中需要更复杂的解析逻辑
                            // 例如，可以分阶段读取，或者使用一个可增长的缓冲区
                            doWrite("-ERR Protocol error: partial request received\r\n");
                            return;
                        }
                        std::string line;
                        std::getline(is, line);
                        full_request += line + "\r\n";
                    }

                    ASYNC_REDIS_SERVER_LOG_DEBUG("Received message:\n"
                                                 << full_request);

                    // 解析并处理请求
                    std::string response = handleRequest(full_request);
                    doWrite(response);
                }
                else if (ec == asio::error::eof ||
                         ec == asio::error::connection_reset)
                {
                    ASYNC_REDIS_SERVER_LOG_INFO(
                        "Connection closed from "
                        << m_socket.remote_endpoint().address().to_string() << ":"
                        << m_socket.remote_endpoint().port());
                }
                else
                {
                    ASYNC_REDIS_SERVER_LOG_INFO("Error on read: " << ec.message());
                }
            });
    }

    void doWrite(const std::string &response)
    {
        auto self(shared_from_this());
        asio::async_write(
            m_socket, asio::buffer(response),
            [this, self, response](const asio::error_code &ec,
                                   std::size_t /*bytes_transferred*/)
            {
                if (!ec)
                {
                    ASYNC_REDIS_SERVER_LOG_DEBUG("Sent response:\n"
                                                 << response);
                    doRead(); // 继续读取下一个请求
                }
                else if (ec == asio::error::eof ||
                         ec == asio::error::connection_reset)
                {
                    ASYNC_REDIS_SERVER_LOG_INFO(
                        "Connection closed from "
                        << m_socket.remote_endpoint().address().to_string() << ":"
                        << m_socket.remote_endpoint().port());
                }
                else
                {
                    ASYNC_REDIS_SERVER_LOG_INFO("Error on write: " << ec.message());
                }
            });
    }

    // 与 Muduo 版本相同的 handleRequest 逻辑
    std::string handleRequest(const std::string &request)
    {
        size_t pos = 0;

        if (request.empty())
        {
            return "-ERR Protocol error: expected '*'\r\n";
        }

        if (request == "PING\r\n")
        {
            return "+PONG\r\n";
        }

        int numElements = 0;
        try
        {
            numElements = std::stoi(request.substr(pos + 1)); // 跳过 '*'
        }
        catch (const std::exception &)
        {
            return "-ERR Protocol error: invalid number of elements\r\n";
        }
        pos = request.find('\n', pos) + 1; // 跳过 '\r\n'

        ASYNC_REDIS_SERVER_LOG_DEBUG("request: " << request << '\n');
        ASYNC_REDIS_SERVER_LOG_DEBUG("Number of elements: " << numElements << '\n');

        std::vector<std::string> args;

        for (int i = 0; i < numElements; ++i)
        {
            if (pos >= request.size() || request[pos] != '$')
            {
                ASYNC_REDIS_SERVER_LOG_DEBUG(
                    "pos = " << pos << ", i = " << i << ", last args = "
                             << (args.empty() ? "N/A" : args.back()) << '\n');
                ASYNC_REDIS_SERVER_LOG_DEBUG("-ERR Protocol error: expected '$'\r\n");
                return "-ERR Protocol error: expected '$'\r\n";
            }

            int len = 0;
            std::string valueLen;
            int nextNPos;
            try
            {
                nextNPos = request.find('\n', pos);
                len = std::stoi(request.substr(pos + 1)); // 跳过 '$'
            }
            catch (const std::exception &)
            {
                ASYNC_REDIS_SERVER_LOG_DEBUG(
                    "-ERR Protocol error: invalid bulk string length\r\n");
                return "-ERR Protocol error: invalid bulk string length\r\n";
            }
            pos = nextNPos + 1; // 跳过 '$' 值 \r\n
            if (pos + len > request.size())
            {
                ASYNC_REDIS_SERVER_LOG_DEBUG(
                    "-ERR Protocol error: bulk string length exceeds request size\r\n");
                return "-ERR Protocol error: bulk string length exceeds request "
                       "size\r\n";
            }
            args.push_back(request.substr(pos, len));
            nextNPos = request.find('\n', pos);
            pos = nextNPos + 1; // 跳过数据和/r/n
        }
        ASYNC_REDIS_SERVER_LOG_DEBUG("Parsed Request: ");
        for (const auto &arg : args)
        {
            ASYNC_REDIS_SERVER_LOG_DEBUG(arg << " ");
        }
        ASYNC_REDIS_SERVER_LOG_DEBUG('\n');

        // 处理命令 (与 Muduo 版本相同)
        switch (string2Ops(args[0]))
        {
        case OPS::PING:
            return "+PONG\r\n";
        case OPS::FLUSHALL:
            return flushallHandler(m_redis);
        case OPS::SAVE:
            return saveHandler(m_redis);
        case OPS::SET:
            return setHandler(args, m_redis);
        case OPS::GET:
            return getHandler(args, m_redis);
        case OPS::DEL:
            return delHandler(args, m_redis);
        case OPS::INCR:
            return incrHandler(args, m_redis);
        case OPS::DECR:
            return decrHandler(args, m_redis);
        case OPS::EXPIRE:
            return expireHandler(args, m_redis);
        case OPS::TTL:
            return ttlHandler(args, m_redis);
        case OPS::HSET:
            return hsetHandler(args, m_redis);
        case OPS::HGET:
            return hgetHandler(args, m_redis);
        case OPS::HDEL:
            return hdelHandler(args, m_redis);
        case OPS::HKEYS:
            return hkeysHandler(args, m_redis);
        case OPS::LLEN:
            return llenHandler(args, m_redis);
        case OPS::LPUSH:
            return lpushHandler(args, m_redis);
        case OPS::RPUSH:
            return rpushHandler(args, m_redis);
        case OPS::LPOP:
            return lpopHandler(args, m_redis);
        case OPS::RPOP:
            return rpopHandler(args, m_redis);
        case OPS::LRANGE:
            return lrangeHandler(args, m_redis);
        case OPS::ZADD:
            return zaddHandler(args, m_redis);
        case OPS::ZCARD:
            return zcardHandler(args, m_redis);
        case OPS::ZINCRBY:
            return zincrbyHandler(args, m_redis);
        case OPS::ZRANGE:
            return zrangeHandler(args, m_redis);
        case OPS::ZRANK:
            return zrankHandler(args, m_redis);
        case OPS::ZSCORE:
            return zscoreHandler(args, m_redis);
        case OPS::ZREM:
            return zremHandler(args, m_redis);
        case OPS::SADD:
            return saddHandler(args, m_redis);
        case OPS::SMEMBERS:
            return smembersHandler(args, m_redis);
        case OPS::SCARD:
            return scardHandler(args, m_redis); // SISMEMBER 的 args[0] 是 SCARD
        case OPS::SISMEMBER:
            return sismemberHandler(args, m_redis);
        case OPS::SREM:
            return sremHandler(args, m_redis);
        default:
            return "-ERR unknown command '" + args[0] + "'\r\n";
        }
    }

    tcp::socket m_socket;
    asio::streambuf m_buffer; // 使用 streambuf 处理读入的数据
    RedisWrapper &m_redis;    // 数据库实例，通过引用传递
};

class RedisServer
{

public:

    RedisServer(asio::io_context &io_context, unsigned short port)
        : m_acceptor(io_context, tcp::endpoint(tcp::v4(), port))
        , m_redis("example_db")
    { // 初始化 RedisWrapper
        doAccept();
    }

private:

    void doAccept()
    {
        m_acceptor.async_accept(
            [this](const asio::error_code &ec, tcp::socket socket)
            {
                if (!ec)
                {
                    std::make_shared<RedisSession>(std::move(socket), m_redis)->start();
                }
                else
                {
                    ASYNC_REDIS_SERVER_LOG_INFO("Error on accept: " << ec.message());
                }
                doAccept(); // 继续接受新的连接
            });
    }

    tcp::acceptor m_acceptor;
    RedisWrapper m_redis; // 数据库实例
};

int main()
{
    try
    {
        asio::io_context io_context;
        g_io_context = &io_context;
        // 注册信号
        std::signal(SIGINT, signalHandler);
        std::signal(SIGTERM, signalHandler);
        RedisServer server(io_context, 6379); // Redis 默认端口
        io_context.run();                     // 运行事件循环
    }
    catch (std::exception &e)
    {
        std::cerr << "Exception: " << e.what() << std::endl;
    }

    return 0;
}
