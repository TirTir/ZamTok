using System.Net;
using System.Net.Sockets;
using System.Text;

namespace ServerNetwork
{
  public class ServerManager
  {
    public event Action<string, string> OnConnected; // connection notice
    public event Action<string> OnMessageReceived; // message received notice
    public event Action<string> OnDisconnected; // disconnect notice
    protected Socket? socket;
    protected EndPoint? endPoint;
    // Chat room ID -> users in the room
    private readonly Dictionary<int, List<(string, Socket)>> ConnectedClients = new Dictionary<int, List<(string, Socket)>>();

    private readonly Dictionary<string, int> ChatRooms = new Dictionary<string, int>();
    private readonly object LockObject = new object();
    public void StartServer() {
      int port = 8888;
      string host = Dns.GetHostName();
      IPHostEntry ipHost = Dns.GetHostEntry(host);
      IPAddress ipAddr = IPAddress.Parse("127.0.0.1");

      try
      {
        // Create TCP socket
        socket = new(
          addressFamily: AddressFamily.InterNetwork,
          socketType: SocketType.Stream,
          protocolType: ProtocolType.Tcp
        );

        // Set endpoint
        endPoint = new IPEndPoint(ipAddr, port);
        
        if (socket == null || endPoint == null)
        {
          Console.WriteLine("소켓 생성 실패");
          return;
        }

        socket.Bind(endPoint!);
        socket.Listen(10);      
        Console.WriteLine($"서버가 {port} 포트에서 시작되었습니다.");

        Task.Run(() => ConnectClients(socket));
      }
      catch (Exception ex)
      {
        Console.WriteLine($"서버 시작 오류: {ex.Message}");
      }
    }
    public void StopServer()
    {
      socket?.Shutdown(SocketShutdown.Both);
      socket?.Close();
      socket = null;
    }
    private async Task BroadCast(int chatRoomId, string message)
    {
      byte[] buffer = Encoding.UTF8.GetBytes(message);
      lock(LockObject)
      {
        // nickname, socket list
        List<(string, Socket)> clients = ConnectedClients[chatRoomId];
        foreach (var client in clients)
        {
          try
          {
            client.Item2.SendAsync(new ArraySegment<byte>(buffer, 0, buffer.Length), SocketFlags.None); // async send to the client
          }
          catch (Exception ex)
          {
            Console.WriteLine($"메시지 전송 오류: {ex.Message}");
          }
        }
      }
    }
    private async Task ConnectClients(Socket serverSocket)
    {
      string chatName = "";
      string clientName = "";
      int chatRoomId = 0;

      while(true)
      {
        try 
        {
          Socket clientSocket = await serverSocket.AcceptAsync();
          if (clientSocket.Connected)
          {
            // User info - nickname
            byte[] buffer = new byte[1024];
            int received = await Task.Run(() => clientSocket.Receive(buffer));
            string clientInfo = Encoding.UTF8.GetString(buffer, 0, received).TrimEnd('\0');

            // Chat room ID -> users in the room
            string[] info = clientInfo.Split('|');
            chatName = info[0];
            clientName = info[1];

            // Concurrency control
            lock(LockObject)
            {
              // Unknown chat room -> create a new one
              if (!ChatRooms.ContainsKey(chatName))
              {
                int temp = ChatRooms.Count + 1;
                ChatRooms[chatName] = temp;
                ConnectedClients[temp] = new List<(string, Socket)>();
              }

              chatRoomId = ChatRooms[chatName];
              ConnectedClients[chatRoomId].Add((clientName, clientSocket));
            }
            
            // Update UI
            if (Application.OpenForms.Count > 0)
            {
              Application.OpenForms[0].BeginInvoke(new Action(() => {
                OnConnected?.Invoke(chatName, clientName);
              }));
            }
            
            // Join notice
            Console.WriteLine($"{clientName}님이 {chatName}에 입장하셨습니다.");
            OnMessageReceived?.Invoke($"{clientName}님이 {chatName}에 입장하셨습니다.");
            await BroadCast(chatRoomId, $"{clientName}님이 {chatName}에 입장하셨습니다.");
            
            // Start receiving messages
            _ = Task.Run(() => ReceiveMessages(clientSocket, chatRoomId, clientName));
          }

          // On disconnect
          if (clientSocket.Connected == false)
          {
            lock(LockObject)
            {
              ConnectedClients[chatRoomId].Remove((clientName, clientSocket));
              OnDisconnected?.Invoke(clientName);
            }
          }
        }
        catch (Exception ex)
        {
          Console.WriteLine($"클라이언트 연결 오류: {ex.Message}");
        }
      }
    }
    private async Task ReceiveMessages(Socket clientSocket, int chatRoomId, string clientName)
    {
      while(true)
      {
        // if(clientSocket.Connected == false) {
        //   Console.WriteLine($"{clientName}님이 채팅방을 나갔습니다.");
        //   await BroadCast(chatRoomId, $"{clientName}님이 채팅방을 나갔습니다.");
        //   OnDisconnected?.Invoke(clientName);
        //   break;
        // }

        byte[] buffer = new byte[1024];
        int received = await Task.Run(() => clientSocket.Receive(buffer)); // await Task.Run -> run asynchronously

        if (received == 0) 
        {
          // Client disconnected
          Console.WriteLine($"{clientName}님이 채팅방을 나갔습니다.");
          await BroadCast(chatRoomId, $"{clientName}님이 채팅방을 나갔습니다.");
          OnDisconnected?.Invoke(clientName);
          break;
        }

        string message = Encoding.UTF8.GetString(buffer, 0, received).TrimEnd('\0'); // trim padding
        Console.WriteLine($"[{clientName}] 수신: {message}");

        OnMessageReceived?.Invoke($"{clientName} : {message}");
        await BroadCast(chatRoomId, $"{clientName} : {message}");
      }
    }
  }
}