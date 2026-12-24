#pragma once

// Fachbegriffe, die im Buchtext unterpunktet werden. Jeder Eintrag hat einen
// Artikel im Wikipedia-Paket. Alltagswörter fehlen absichtlich. Eigene Begriffe:
// /dictionaries/begriffe.txt auf der SD-Karte, einer je Zeile.
namespace TermList {

inline constexpr const char* TERMS[] = {
    "ACID", "AJAX", "Algorithmus", "AMQP", "Android", "Angular", "Ansible", "API", "ARP", "Artefakt",
    "Authentifizierung", "Autorisierung", "AWS", "Backlog", "Backup", "Bandbreite", "Bash", "Betriebssystem", "BGP",
    "BIOS", "Blockchain", "Bootloader", "Botnet", "Buzzword", "Cache", "Caching", "Cassandra", "CD", "CDN", "Chatbot",
    "CI", "CLI", "Cloud", "Commit", "Compiler", "Container", "CPU", "CRUD", "CSS", "CSV", "CVE", "Dateisystem",
    "Datenbank", "Datenstruktur", "Deadlock", "Debian", "Debugger", "DevOps", "DevSecOps", "DHCP", "DNS", "Docker",
    "Elasticsearch", "Elixir", "Emulator", "Erlang", "Exploit", "FaaS", "Fedora", "Firewall", "Firmware", "Framework",
    "FTP", "Gateway", "Git", "GitHub", "GitLab", "Golang", "Grafana", "GUI", "Hadoop", "Hashfunktion", "Haskell",
    "HDD", "Heap", "Heuristik", "Hochverfügbarkeit", "Honeypot", "HTML", "HTTP", "HTTPS", "Hyper-V", "Hypervisor",
    "IaaS", "ICMP", "IDE", "IDS", "IMAP", "Inferenz", "Interpreter", "IPS", "IPv4", "IPv6", "iSCSI", "Iteration",
    "ITIL", "Java", "JavaScript", "Jenkins", "Jitter", "JSON", "Kafka", "Kanban", "Kernel", "KI", "Kibana", "Kotlin",
    "Kryptographie", "Kubernetes", "KVM", "LAN", "Lastverteilung", "LDAP", "Linker", "Linux", "LLM", "Loadbalancer",
    "Logging", "Lua", "LXC", "Malware", "MariaDB", "Memcached", "MFA", "Microservices", "Middleware",
    "Mikrocontroller", "MongoDB", "Monitoring", "Monolith", "MQTT", "Mutex", "MySQL", "Namespace", "NAS", "NAT",
    "Nebenläufigkeit", "Netzmaske", "Nginx", "Node.js", "NoSQL", "NTP", "NVMe", "OAuth", "OCI", "ORM", "OSPF", "PaaS",
    "PCIe", "Penetrationstest", "Phishing", "PHP", "Pipeline", "PKI", "Podman", "PostgreSQL", "PowerShell",
    "Prometheus", "Proxmox", "Proxy", "Python", "QoS", "Quantencomputer", "Queue", "RAID", "RAM", "Ransomware",
    "RBAC", "REST", "React", "Redis", "Redundanz", "Refactoring", "Rekursion", "Replikation", "Repository",
    "Rollback", "Router", "SaaS", "SAN", "Sandbox", "Scala", "Scrum", "SDK", "Semaphor", "SFTP", "SIEM",
    "Skalierbarkeit", "SMB", "SMTP", "SNMP", "SOAP", "SOC", "Socket", "Splunk", "SQL", "SQLite", "SRE", "SSD", "SSH",
    "SSL", "Stakeholder", "Subnetz", "Switch", "TCP", "TLS", "Tracing", "Traefik", "Transformer", "Trojaner",
    "TypeScript", "Ubuntu", "UDP", "UEFI", "Unix", "URI", "URL", "USB", "Vektordatenbank", "Verschlüsselung",
    "Virtualisierung", "VLAN", "VM", "VMware", "VPN", "WAF", "WAN", "WebAssembly", "Webhook", "Webserver", "XML",
    "XSS", "YAML", "Zero-Day",
};

}  // namespace TermList
