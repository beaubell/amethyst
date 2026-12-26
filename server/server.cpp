/***********************************************************************
 Amethyst-Server
  - Server Class implementations

 Authors (c):
 2006-2023 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "server.h"

namespace amethyst::server {

using boost::asio::ip::tcp;
using boost::asio::ip::udp;

  
Server::Server(const std::string& address, const std::string& port,
    const std::string& config_root)
  : io_context_(),
    acceptorV4_(io_context_),
    acceptorV6_(io_context_),
    connection_manager_(),
    new_connectionV4_(std::make_shared<TCP_Connection>(io_context_, connection_manager_, manifest_)),
    new_connectionV6_(std::make_shared<TCP_Connection>(io_context_, connection_manager_, manifest_)),
    file_root(config_root)
{
    // Open the acceptor with the option to reuse the address (i.e. SO_REUSEADDR).
    tcp::resolver resolver(io_context_);
    const tcp::endpoint endpoint = *resolver.resolve(address, port).begin();
    
    //acceptor_.open(endpoint.protocol());
    acceptorV4_.open(tcp::v4());
    acceptorV4_.set_option(tcp::acceptor::reuse_address(true));
    acceptorV4_.bind(endpoint);
    //acceptor_.bind(tcp::endpoint(boost::asio::ip::tcp::v4(), port));
    acceptorV4_.listen();
    acceptorV4_.async_accept(new_connectionV4_->socket(),
                             [this](const auto& ec){ handle_acceptV4(ec);});

    acceptorV6_.open(tcp::v6());
    acceptorV6_.set_option(tcp::acceptor::reuse_address(true));
    acceptorV6_.bind(endpoint);
    //acceptor_.bind(tcp::endpoint(boost::asio::ip::tcp::v4(), port));
    acceptorV6_.listen();
    acceptorV6_.async_accept(new_connectionV6_->socket(),
                             [this](const auto& ec){ handle_acceptV6(ec);});
      
    // Get file manifest
    manifest_.initialize(config_root);
}

void Server::run()
{
    // The io_context::run() call will block until all asynchronous operations
    // have finished. While the server is running, there is always at least one
    // asynchronous operation outstanding: the asynchronous accept call waiting
    // for new incoming connections.
    io_context_.run();
}

void Server::stop()
{
  // Post a call to the stop function so that server::stop() is safe to call
  // from any thread.
  boost::asio::post(io_context_, [this](){handle_stop();});
}

void Server::handle_acceptV4(const boost::system::error_code& e)
{
  if (!e)
  {
    connection_manager_.start(new_connectionV4_);
    new_connectionV4_ = std::make_shared<TCP_Connection>(io_context_, connection_manager_, manifest_);
    acceptorV4_.async_accept(new_connectionV4_->socket(),
                             [this](const auto& ec){ handle_acceptV4(ec);});
  }
}

void Server::handle_acceptV6(const boost::system::error_code& e)
{
  if (!e)
  {
    connection_manager_.start(new_connectionV6_);
    new_connectionV6_ = std::make_shared<TCP_Connection>(io_context_, connection_manager_, manifest_);
    acceptorV6_.async_accept(new_connectionV6_->socket(),
                             [this](const auto& ec){ handle_acceptV6(ec);});
  }
}

void Server::handle_stop()
{
  // The server is stopped by cancelling all outstanding asynchronous
  // operations. Once all operations have finished the io_context::run() call
  // will exit.
  acceptorV4_.close();
  acceptorV6_.close();
  connection_manager_.stop_all();
}


} // namespace amethyst::server
